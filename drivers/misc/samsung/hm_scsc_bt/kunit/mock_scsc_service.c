/******************************************************************************
 *                                                                            *
 * Copyright (c) 2022 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * scsc_mx driver mock for bluetooth driver unit test                         *
 *                                                                            *
 ******************************************************************************/
#include "../../slsi_core/hm_scsc/scsc_mx_impl.h"
#include "../../slsi_core/hm_scsc/mxlog_transport.h"

#ifndef UNUSED
#define UNUSED(x)       ((void)(x))
#endif

__weak int scsc_mx_module_register_client_module(struct scsc_mx_module_client *module_client)
{
	UNUSED(module_client);
	return 0;
}

__weak void scsc_mx_module_unregister_client_module(struct scsc_mx_module_client *module_client)
{
	UNUSED(module_client);
}

__weak int scsc_mx_service_start(struct scsc_service *service, scsc_mifram_ref ref)
{
	UNUSED(service);
	UNUSED(ref);
	return 0;
}

__weak int scsc_mx_service_stop(struct scsc_service *service)
{
	UNUSED(service);
	return 0;
}

__weak int scsc_mx_service_close(struct scsc_service *service)
{
	UNUSED(service);
	return 0;
}

__weak void scsc_mx_service_mifram_free(struct scsc_service *service, scsc_mifram_ref ref)
{
	UNUSED(service);
	UNUSED(ref);
}

__weak void scsc_mx_service_service_failed(struct scsc_service *service, const char *reason)
{
	UNUSED(service);
	UNUSED(reason);
}
#if IS_ENABLED(CONFIG_SCSC_INDEPENDENT_SUBSYSTEM)
struct scsc_service *scsc_mx_service_open_boot_data_ret = NULL;
__weak struct scsc_service *scsc_mx_service_open_boot_data(struct scsc_mx *mx, enum scsc_service_id id, struct scsc_service_client *client, int *status, void *data, size_t data_sz)
{
	UNUSED(mx);
	UNUSED(id);
	UNUSED(client);
	UNUSED(status);
	UNUSED(data);
	UNUSED(data_sz);
	return scsc_mx_service_open_boot_data_ret;
}
#else
struct scsc_service *scsc_mx_service_open_ret = NULL;
__weak struct scsc_service *scsc_mx_service_open(struct scsc_mx *mx, enum scsc_service_id id, struct scsc_service_client *client, int *status)
{
	UNUSED(mx);
	UNUSED(id);
	UNUSED(client);
	UNUSED(status);
	return scsc_mx_service_open_ret;
}
#endif

__weak void *scsc_mx_service_mif_addr_to_ptr(struct scsc_service *service, scsc_mifram_ref ref)
{
	UNUSED(service);
	return (void *)(uintptr_t)ref;
}

__weak void *scsc_mx_service_mif_addr_to_phys(struct scsc_service *service, scsc_mifram_ref ref)
{
	UNUSED(service);
	return (void *)(uintptr_t)ref;
}

__weak int scsc_mx_service_mif_ptr_to_addr(struct scsc_service *service, void *mem_ptr, scsc_mifram_ref *ref)
{
	UNUSED(service);
	*ref = (uintptr_t)mem_ptr;
	return 0;
}

__weak int scsc_mx_service_mifram_alloc(struct scsc_service *service, size_t nbytes, scsc_mifram_ref *ref, u32 align)
{
	UNUSED(service);
	UNUSED(nbytes);
	UNUSED(ref);
	UNUSED(align);
	return 0;
}

__weak struct scsc_bt_audio_abox *scsc_mx_service_get_bt_audio_abox(struct scsc_service *service)
{
	UNUSED(service);
	return NULL;
}

__weak void scsc_service_mifintrbit_bit_clear(struct scsc_service *service, int which_bit)
{
	UNUSED(service);
	UNUSED(which_bit);
}

__weak void scsc_service_mifintrbit_bit_set(struct scsc_service *service, int which_bit, enum scsc_mifintr_target dir)
{
	UNUSED(service);
	UNUSED(which_bit);
	UNUSED(dir);
}

__weak int scsc_service_mifintrbit_register_tohost(struct scsc_service *service, void (*handler)(int irq, void *data), void *data)
{
	UNUSED(service);
	UNUSED(handler);
	UNUSED(data);
	return 0;
}

__weak int scsc_service_mifintrbit_unregister_tohost(struct scsc_service *service, int which_bit)
{
	UNUSED(service);
	UNUSED(which_bit);
	return 0;
}

__weak int scsc_service_mifintrbit_alloc_fromhost(struct scsc_service *service, enum scsc_mifintr_target dir)
{
	UNUSED(service);
	UNUSED(dir);
	return 0;
}

__weak int scsc_service_mifintrbit_free_fromhost(struct scsc_service *service, int which_bit, enum scsc_mifintr_target dir)
{
	UNUSED(service);
	UNUSED(which_bit);
	UNUSED(dir);
	return 0;
}

__weak int scsc_service_force_panic(struct scsc_service *service)
{
	UNUSED(service);
	return 0;
}

__weak int mx140_file_request_conf(struct scsc_mx *mx, const struct firmware **conf, const char *config_path, const char *filename)
{
	UNUSED(mx);
	UNUSED(conf);
	UNUSED(config_path);
	UNUSED(filename);
	return 0;
}

__weak void mx140_file_release_conf(struct scsc_mx *mx, const struct firmware *conf)
{
	UNUSED(mx);
	UNUSED(conf);
}

__weak struct device *scsc_mx_get_device(struct scsc_mx *mx)
{
	UNUSED(mx);
	return NULL;
}

__weak struct mxlog_transport *scsc_mx_get_mxlog_transport_wpan(struct scsc_mx *mx)
{
	UNUSED(mx);
	return NULL;
}

__weak bool mxman_recovery_disabled(void)
{
	return true;
}

#ifdef CONFIG_SCSC_QOS
__weak int scsc_service_pm_qos_add_request(struct scsc_service *service, enum scsc_qos_config config)
{
	UNUSED(service);
	UNUSED(config);
	return 0;
}

__weak int scsc_service_pm_qos_update_request(struct scsc_service *service, enum scsc_qos_config config)
{
	UNUSED(service);
	UNUSED(config);
	return 0;
}

__weak int scsc_service_pm_qos_remove_request(struct scsc_service *service)
{
	UNUSED(service);
	return 0;
}
#endif

__weak int mxlogger_register_global_observer_class(char *name, uint8_t class, int subsystem)
{
	UNUSED(name);
	UNUSED(class);
	UNUSED(subsystem);
	return 0;
}

__weak int mxlogger_unregister_global_observer(char *name, int subsystem)
{
	UNUSED(name);
	UNUSED(subsystem);
	return 0;
}

__weak void srvman_wake_up_mxlog_thread_for_fwsnoop(void *data)
{
	UNUSED(data);
}

__weak int scsc_log_collector_register_client(struct scsc_log_collector_client *collect_client)
{
	UNUSED(collect_client);
	return 0;
}

__weak int scsc_log_collector_unregister_client(struct scsc_log_collector_client *collect_client)
{
	UNUSED(collect_client);
	return 0;
}

__weak void scsc_log_collector_schedule_collection(enum scsc_log_reason reason, u16 reason_code)
{
	UNUSED(reason);
	UNUSED(reason_code);
}

__weak int scsc_log_collector_write(char __user *buf, size_t count, u8 align)
{
	UNUSED(buf);
	UNUSED(count);
	UNUSED(align);
	return 0;
}

/* scsc_logring_main.h */
__weak int scsc_printk_tag(int force, int tag, const char *fmt, ...)
{
	int     ret = 0;
	va_list args;

	va_start(args, fmt);
	ret = vprintk(fmt, args);
	va_end(args);
	return ret;
}

// This is a script to run android_configcmd that converts HTF to HCF
__weak int call_wlbtd(const char *script_path)
{
	UNUSED(script_path);
	return 0;
}

#include <linux/slab.h>

// for UT gating, but not for local Kunit
__weak int call_wlbtd_request_binary(const char *file_path, const uint8_t **binary, size_t *bytes)
{
	const char *mock_data = "MOCK_HCF_CONFIG";
	size_t mock_size = strlen(mock_data) + 1;

	pr_info("Mock call_wlbtd_request_binary: simulating read of '%s'\n", file_path);

	uint8_t *buf = kmalloc(mock_size, GFP_KERNEL);
	if (!buf) {
		pr_err("Mock call_wlbtd_request_binary: failed to allocate memory\n");
		*binary = NULL;
		*bytes = 0;
		return -ENOMEM;
	}

	memcpy(buf, mock_data, mock_size);
	*binary = buf;
	*bytes = mock_size;

	pr_info("Mock call_wlbtd_request_binary: returned %zu bytes\n", *bytes);
	return 0;
}

__weak int mxlogger_unregister_global_observer_class(char *name, uint8_t class)
{
	UNUSED(name);
	UNUSED(class);
	return 0;
}

