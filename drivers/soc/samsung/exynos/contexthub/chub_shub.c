#include "chub.h"
#include "comms.h"
#include "chub_shub.h"

#include <linux/firmware.h>
#include <soc/samsung/exynos/nanohub.h>


struct nanohub_ipc_data *ipc_data;
struct raw_notifier_head ipc_notifier_chain;
struct raw_notifier_head dump_notifier_chain;

void set_contexthub_info(struct nanohub_ipc_data *data)
{
	ipc_data = data;
}

void contexthub_dump_notifier_call(int val, struct contexthub_dump *dump)
{
	raw_notifier_call_chain(&dump_notifier_chain, val, dump);
}

void contexthub_ipc_notifier_call(void *cookie, void *buf, uint32_t len)
{
	struct contexthub_ipc_data packet;
	packet.size = len;
	packet.data = buf;
	raw_notifier_call_chain(&ipc_notifier_chain, 0, &packet);
}

int contexthub_ipc_notifier_register(struct notifier_block *nb)
{
	return raw_notifier_chain_register(&ipc_notifier_chain, nb);
}
EXPORT_SYMBOL(contexthub_ipc_notifier_register);

int contexthub_ipc_notifier_unregister(struct notifier_block *nb)
{
	return raw_notifier_chain_unregister(&ipc_notifier_chain, nb);
}
EXPORT_SYMBOL(contexthub_ipc_notifier_unregister);

int contexthub_dump_notifier_register(struct notifier_block *nb)
{
	return raw_notifier_chain_register(&dump_notifier_chain, nb);
}
EXPORT_SYMBOL(contexthub_dump_notifier_register);

int contexthub_dump_notifier_unregister(struct notifier_block *nb)
{
	return raw_notifier_chain_unregister(&dump_notifier_chain, nb);
}
EXPORT_SYMBOL(contexthub_dump_notifier_unregister);

int contexthub_poweron_call(void)
{
	return contexthub_poweron(&ipc_data->device->dev);
}
EXPORT_SYMBOL(contexthub_poweron_call);

int contexthub_reset_call(bool force_load)
{
	//return contexthub_power_reset(&ipc_data->device);
	return contexthub_hw_reset(&ipc_data->device->dev, RESET_USER);
}
EXPORT_SYMBOL(contexthub_reset_call);

int contexthub_ipc_write_call(uint8_t *tx, int length, int timeout)
{
	return nanohub_ipc_write(ipc_data, tx, length, timeout);
}
EXPORT_SYMBOL(contexthub_ipc_write_call);

void get_chub_current_sram_dump(void)
{
	struct contexthub_dump dump;

	dump.reason = 0;
	dump.dump = ipc_data->iomem.sram;
	dump.size = ipc_data->iomem.sram_size;

	contexthub_dump_notifier_call(CHUB_DUMPSTATE, &dump);
}
EXPORT_SYMBOL(get_chub_current_sram_dump);

int ipc_get_chub_mem_size(void)
{
	return ipc_data->iomem.sram_size;
}
EXPORT_SYMBOL(ipc_get_chub_mem_size);
