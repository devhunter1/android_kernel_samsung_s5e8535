// SPDX-License-Identifier: GPL-2.0
/****************************************************************************
 *
 * Copyright (c) 2012 - 2023 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

#include <linux/types.h>
#include <linux/mutex.h>
#include <soc/samsung/shm_ipc.h>
#include <dt-bindings/soc/samsung/exynos-cpif.h>

#include "scsc_dctas.h"

static DEFINE_MUTEX(dctas_mutex);

struct scsc_bt_dctas dctas;

#ifdef CONFIG_SCSC_BT_KUNIT_TEST
extern unsigned long mock_cp_shmem_get_base(u32 idx);
#define cp_shmem_get_base(idx) mock_cp_shmem_get_base(idx)

extern void __iomem *mock_cp_shmem_get_nc_region(unsigned long base, u32 size);
#define cp_shmem_get_nc_region(base, size) mock_cp_shmem_get_nc_region(base, size)

extern u32 mock_cp_shmem_get_size(u32 idx);
#define cp_shmem_get_size(idx) mock_cp_shmem_get_size(idx)
#endif

/**
 * get_cp_baseaddr - Get the base address of the CP shared memory region.
 *
 * This function retrieves the base address of the CP shared memory region and
 * initializes the cp_base_addr field.
 *
 * Returns 0 on success, otherwise returns -1.
 */
static int get_cp_baseaddr(void)
{
	if (cp_shmem_get_base(SHMEM_WIFI)) {
		dctas.cp_base_addr =
			cp_shmem_get_nc_region(cp_shmem_get_base(SHMEM_WIFI),
					       cp_shmem_get_size(SHMEM_WIFI));
		if (dctas.cp_base_addr)
			return 0;
	}
	return -1;
}

/**
 * scsc_bt_dctas_wpan_on - Function to handle BT ON event.
 *
 * This function cancels scsc_bt_dctas_average_work.
 */
void scsc_bt_dctas_wpan_on(void)
{
	if (!dctas.dctas_initialized) {
		SCSC_TAG_ERR(BT_COMMON, "dctas was not initialized.\n");
		return;
	}

	mutex_lock(&dctas_mutex);
	cancel_delayed_work(&dctas.wpan_off_average_work);
	SCSC_TAG_DEBUG(BT_COMMON, "Cancel wpan_off_average_work.\n");
	mutex_unlock(&dctas_mutex);
}

/**
 * scsc_bt_dctas_wpan_off - Function to handle BT OFF event.
 *
 * This function sets scsc_bt_dctas_average_work.
 */
void scsc_bt_dctas_wpan_off(void)
{
	if (!dctas.dctas_initialized) {
		SCSC_TAG_ERR(BT_COMMON, "dctas was not initialized.\n");
		return;
	}

	mutex_lock(&dctas_mutex);
	schedule_delayed_work(&dctas.wpan_off_average_work,
			      msecs_to_jiffies(DCTAS_TURN_OFF_30S));
	SCSC_TAG_DEBUG(BT_COMMON, "Schedule wpan_off_average_work.\n");
	mutex_unlock(&dctas_mutex);
}

/**
 * scsc_bt_dctas_average_work - Worker function for handling BT off operations.
 * @work: Pointer to the work structure.
 *
 * This function sets DCTAS_AVERAGE_LOW in the shared memory region after
 * a certain period of BT off.
 */
void scsc_bt_dctas_average_work(struct work_struct *work)
{
	mutex_lock(&dctas_mutex);
	wake_lock(&dctas.wpan_wl_dctas);

	CP_SHMEM_WRITE_U8(dctas, OFFSET_WPAN_TEAR_COUNTER,
			  CP_SHMEM_READ_U8(dctas, OFFSET_WPAN_TEAR_COUNTER) + 1);
	/* Memory barrier when updating wifi tear counter */
	smp_wmb();
	SCSC_TAG_DEBUG(BT_COMMON, "BT tear counter : %d\n",
		       CP_SHMEM_READ_U8(dctas, OFFSET_WPAN_TEAR_COUNTER));

	CP_SHMEM_WRITE_U8(dctas, OFFSET_WPAN_STATE, DCTAS_STATE_NOT_ASSIGNED);
	CP_SHMEM_WRITE_U8(dctas, OFFSET_WPAN_AVERAGE, DCTAS_AVERAGE_LOW);

	/* Memory barrier when updating wifi tear counter */
	smp_wmb();
	CP_SHMEM_WRITE_U8(dctas, OFFSET_WPAN_TEAR_COUNTER,
			  CP_SHMEM_READ_U8(dctas, OFFSET_WPAN_TEAR_COUNTER) + 1);
	SCSC_TAG_DEBUG(BT_COMMON, "BT tear counter : %d\n",
		       CP_SHMEM_READ_U8(dctas, OFFSET_WPAN_TEAR_COUNTER));

	wake_unlock(&dctas.wpan_wl_dctas);
	mutex_unlock(&dctas_mutex);

	SCSC_TAG_DEBUG(BT_COMMON, "Set state: %d, average : %d\n",
		       DCTAS_STATE_NOT_ASSIGNED, DCTAS_AVERAGE_LOW);
}

/**
 * init_dctas - Initialize the DCTAS module.
 *
 * This function initializes the DCTAS module by creating wakelocks,
 * and scheduling the necessary work queues.
 */
void scsc_bt_dctas_init(void)
{
	wake_lock_init(NULL, &dctas.wpan_wl_dctas.ws, "wpan_wl_dctas");

	if (get_cp_baseaddr()) {
		SCSC_TAG_ERR(BT_COMMON, "get cp base addr failed\n");
		return;
	}

	INIT_DELAYED_WORK(&dctas.wpan_off_average_work,
			  scsc_bt_dctas_average_work);

	dctas.dctas_initialized = true;
}

/**
 * deinit_dctas - Deinitialize the DCTAS module.
 *
 * This function deinitializes the DCTAS module by destroying the wakelock,
 * and canceling any scheduled work queues,
 * It also sets the dctas_initialized flag to false to indicate that
 * the module is no longer initialized.
 */
void scsc_bt_dctas_deinit(void)
{
	wake_lock_destroy(&dctas.wpan_wl_dctas);

	if (!dctas.dctas_initialized)
		return;

	cancel_delayed_work_sync(&dctas.wpan_off_average_work);

	dctas.dctas_initialized = false;
}
