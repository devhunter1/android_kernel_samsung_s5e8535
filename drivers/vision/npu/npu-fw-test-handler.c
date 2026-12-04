
#include <linux/wait.h>
#include <linux/slab.h>
#include <linux/limits.h>
#include <linux/device.h>
#include <asm/cacheflush.h>

#include "include/npu-preset.h"
#include "npu-log.h"
#include "npu-device.h"
#include "include/npu-common.h"
#include "npu-session.h"
#include "npu-qos.h"
#include "npu-util-statekeeper.h"
#include "include/npu-binary.h"
#include "include/npu-errno.h"
#include "npu-hw-device.h"

/* State management */
typedef enum {
	FW_TEST_STATE_UNLOADED = 0,
	FW_TEST_STATE_LOADED,
	FW_TEST_STATE_EXECUTING,
	FW_TEST_STATE_INVALID,
} fw_test_state_e;

const char *FW_TEST_STATE_NAME[FW_TEST_STATE_INVALID + 1]
	= {"UNLOADED", "LOADED", "EXECUTING", "INVALID"};

static const u8 fw_test_state_transition[][STATE_KEEPER_MAX_STATE] = {
	/* From    -   To       UNLOADED        LOADED          EXECUTING       INVALID*/
	/* UNLOADED     */ {    0,              1,              0,              0},
	/* LOADED       */ {    1,              1,              1,              0},
	/* EXECUTING    */ {    0,              1,              0,              0},
	/* INVALID      */ {    0,              0,              0,              0},
};

/* Reference to manage object */
static struct npu_fw_test_handler *ft_handle;

static struct device *get_dev_from_session(struct npu_session *sess)
{
	struct npu_vertex_ctx	*ctx;
	struct npu_vertex	*vertex;
	struct npu_device	*device;
	struct device		*dev;

	ctx = &sess->vctx;
	vertex = ctx->vertex;
	device = container_of(vertex, struct npu_device, vertex);
	dev = device->dev;
	return dev;
}

__attribute__((unused)) static int load_fw_utc_vector(struct npu_session *sess, struct vs4l_param *param)
{
	struct device			*dev;
	char				*vector_path;
	size_t				vector_len = 0;
	int				ret;
	struct npu_binary		vector_binary = {
		.dev = NULL,
	};
	struct npu_memory_buffer	*test_buf;

	if (unlikely(!ft_handle)) {
		npu_err("Failed to get npu_fw_test_handler\n");
		return -EINVAL;
	}

	dev = get_dev_from_session(sess);
	test_buf = ft_handle->unittest_buf;

	if (!SKEEPER_IS_TRANSITABLE(&ft_handle->sk, FW_TEST_STATE_LOADED))
		return -EPERM;

	vector_path = kzalloc(PATH_MAX, GFP_KERNEL);
	if (!vector_path) {
		ret = -ENOMEM;
		goto err_exit;
	}

	/* Retreve vector filename from parameter */
	if (param->size <= 0 || param->size >= PATH_MAX) {
		npu_err("Invalid size specified : %u\n", param->size);
		ret = -ERANGE;
		goto err_exit;
	}
	if (!param->addr) {
		npu_err("Invalid addr specified : %lu\n", param->addr);
		ret = -EINVAL;
		goto err_exit;
	}
	ret = copy_from_user(vector_path, (__user void *)param->addr, param->size);
	if (ret) {
		npu_err("copy_from_user failed(%d)\n", ret);
		ret = -EFAULT;
		goto err_exit;
	}
	vector_path[param->size] = '\0';
	npu_dbg("Loading FW test vector from : %s\n", vector_path);

	ret = npu_fw_vector_load(&vector_binary, test_buf->dma.vaddr, vector_len);
	if (ret) {
		npu_err("npu_fw_vector_load([%s%s], %pK, %zu) failed : %d\n",
			"/vendor/firmware/", NPU_FW_VECTOR_NAME, test_buf->dma.vaddr, vector_len, ret);
		ret = -ECANCELED;
		goto err_exit;
	}

	/* Transition state */
	npu_statekeeper_transition(&ft_handle->sk, FW_TEST_STATE_LOADED);

	ret = 0;

err_exit:
	if (vector_path)
		kfree(vector_path);

	npu_trace("complete ret = %d\n", ret);
	return ret;
}

static int fw_utc_save_result_cb(struct npu_session *sess, struct nw_result result)
{
	ft_handle->result = result;
	atomic_set(&ft_handle->wait_flag, 1);
	npu_info("FW test result received : [%u]\n", result.result_code);

	if (sess != ft_handle->cur_sess) {
		npu_warn("Session mismatch [%pK] / [%pK]. Something wrong.\n",
			sess, ft_handle->cur_sess);
	} else {
		/* Wake-up user thread */
		wake_up_all(&ft_handle->wq);
	}

	return 0;
}

static int execute_fw_utc_vector(struct npu_session *sess, struct vs4l_param *param)
{
	int				ret = 0;
	struct npu_nw			nw;
	struct npu_system		*system;

	if (unlikely(!ft_handle)) {
		npu_err("Failed to get npu_fw_test_handler\n");
		return -EINVAL;
	}

	if (!SKEEPER_IS_TRANSITABLE(&ft_handle->sk, FW_TEST_STATE_EXECUTING))
		return -EPERM;

	npu_statekeeper_transition(&ft_handle->sk, FW_TEST_STATE_EXECUTING);

	/* Setting QoS to make the NPU at operation clock */
	system = container_of(ft_handle, struct npu_system, npu_fw_test_handler);
	if (unlikely(!system)) {
		npu_err("Failed to get npu_system\n");
		return -EINVAL;
	}

	npu_qos_open(system);

	/* Prepare npu_nw message */
	/* TODO: It is good to have common initialzier for npu_nw */
	memset(&nw, 0, sizeof(nw));
	nw.uid = sess->uid;
	nw.session = sess;
	nw.cmd = NPU_NW_CMD_FW_TC_EXECUTE;
	nw.param0 = param->offset;
	nw.param1 = param->addr;
	nw.magic_tail = NPU_NW_MAGIC_TAIL;

	npu_uinfo("Executing FW test #%u\n", sess, sess->hids, nw.param0);

	/* Setting callback */
	nw.notify_func = fw_utc_save_result_cb;
	ft_handle->cur_sess = sess;	/* For sanity check */

	/* Post message and wait until the callback is invoked */
	atomic_set(&ft_handle->wait_flag, 0);
	ret = proto_drv_handler_nw_requested(&nw);
	if (ret) {
		npu_uerr("nw_requested failed : (%d)\n", sess, sess->hids, ret);
		goto qos_off;
	}

	/* Collect result */
	ret = wait_event_timeout(
		ft_handle->wq,
		atomic_read(&ft_handle->wait_flag) > 0,
		FW_TC_EXEC_TIMEOUT);

	/* Construct return value */
	if (ret == 0) {
		/* Timeout and result is not available */
		npu_uerr("Test timeout\n", sess, sess->hids);
		ret = -ETIMEDOUT;
	} else {
		npu_uinfo("Test finished with code [%u]\n", sess, sess->hids, ft_handle->result.result_code);
		/* Set result value */
		ret = 0;
		if(ft_handle->result.result_code)
			ret = -EBADMSG;
	}

qos_off:
	npu_qos_close(system);

	ft_handle->cur_sess = NULL;
	npu_statekeeper_transition(&ft_handle->sk, FW_TEST_STATE_LOADED);
	npu_trace("complete with result [%d]\n", ret);
	return ret;
}

int npu_fw_test_initialize(struct npu_system *system)
{

	ft_handle = &(system->npu_fw_test_handler);
	memset(ft_handle, 0, sizeof(*ft_handle));

	/* Initialize state keeper */
	npu_statekeeper_initialize(
		&ft_handle->sk, FW_TEST_STATE_INVALID,
		FW_TEST_STATE_NAME, fw_test_state_transition);

	/* Keep reference to device and DRAM buffer */
	ft_handle->dev = &(system->pdev->dev);
	ft_handle->unittest_buf = npu_get_mem_area(system, "fwunittest");

	/* Initialize wait q */
	init_waitqueue_head(&ft_handle->wq);

	npu_info("fw_test : initialized.\n");
	return 0;
}

int fw_test_s_param_handler(struct npu_session *sess, struct vs4l_param *param)
{
	int ret;
	struct npu_vertex_ctx *vctx = &sess->vctx;

	if (!(vctx->state & BIT(NPU_VERTEX_POWER))) {
		npu_iserr("invalid state(%X)\n", vctx, sess, sess->hids, vctx->state);
		return -EPERM;
	}

	switch (param->target) {
	case NPU_S_PARAM_FW_UTC_LOAD:
		ret = load_fw_utc_vector(sess, param);
		return 0;

	case NPU_S_PARAM_FW_UTC_EXECUTE:
		ret = execute_fw_utc_vector(sess, param);
		return ret;

	default:
		/* Unknown set param command -> Pass to next handler */
		return -EOPNOTSUPP;
	}
}
