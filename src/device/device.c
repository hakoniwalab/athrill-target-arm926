#include "device.h"
#include "athrill_device_if.h"
#include "concrete_executor/target/dbg_target_serial.h"
#include "cpuemu_ops.h"
#include "mpu.h"
#include "mpu_ops.h"
#include <stdio.h>
#include <stdlib.h>

ATHRILL_MPU_MAP_DEFINITION;

static AthrillDeviceRuntime *runtime;

typedef struct {
	const AthrillDeviceMmioOps *ops;
	void *instance;
} DeviceRegisters;

static DeviceRegisters registers[MPU_CONFIG_REGION_NUM];

static void end_batch(void *target)
{
	(void)target;
	virtual_cpu.cores[0].core.device_accessed = TRUE;
}

static Std_ReturnType read_register(MpuAddressRegionType *region, uint32 address, uint32 size, uint32 *value)
{
	const DeviceRegisters *device = (const DeviceRegisters *)region->data;
	uint64 data = 0;

	end_batch(NULL);
	if (device->ops->read(device->instance, address, size, &data) != 0) {
		return STD_E_SEGV;
	}
	*value = (uint32)data;
	return STD_E_OK;
}

static Std_ReturnType write_register(MpuAddressRegionType *region, uint32 address, uint32 size, uint32 value)
{
	const DeviceRegisters *device = (const DeviceRegisters *)region->data;

	end_batch(NULL);
	return device->ops->write(device->instance, address, size, value) == 0 ? STD_E_OK : STD_E_SEGV;
}

static Std_ReturnType get8(MpuAddressRegionType *region, CoreIdType id, AthrillAddrType address, uint8 *value)
{
	uint32 data = 0;
	(void)id;
	Std_ReturnType err = read_register(region, address, 1, &data);
	*value = (uint8)data;
	return err;
}

static Std_ReturnType get16(MpuAddressRegionType *region, CoreIdType id, AthrillAddrType address, uint16 *value)
{
	uint32 data = 0;
	(void)id;
	Std_ReturnType err = read_register(region, address, 2, &data);
	*value = (uint16)data;
	return err;
}

static Std_ReturnType get32(MpuAddressRegionType *region, CoreIdType id, AthrillAddrType address, uint32 *value)
{
	(void)id;
	return read_register(region, address, 4, value);
}

static Std_ReturnType put8(MpuAddressRegionType *region, CoreIdType id, AthrillAddrType address, uint8 value)
{
	(void)id;
	return write_register(region, address, 1, value);
}

static Std_ReturnType put16(MpuAddressRegionType *region, CoreIdType id, AthrillAddrType address, uint16 value)
{
	(void)id;
	return write_register(region, address, 2, value);
}

static Std_ReturnType put32(MpuAddressRegionType *region, CoreIdType id, AthrillAddrType address, uint32 value)
{
	(void)id;
	return write_register(region, address, 4, value);
}

static Std_ReturnType get_pointer(MpuAddressRegionType *region, CoreIdType id, AthrillAddrType address, uint8 **data)
{
	(void)region;
	(void)id;
	(void)address;
	(void)data;
	return STD_E_SEGV;
}

static MpuAddressRegionOperationType region_ops = {
	.get_data8 = get8, .get_data16 = get16, .get_data32 = get32,
	.put_data8 = put8, .put_data16 = put16, .put_data32 = put32,
	.get_pointer = get_pointer,
};

static sint32 register_mmio(void *target, uint64 address, uint64 size, const AthrillDeviceMmioOps *ops,
	void *instance, AthrillDeviceMmioToken *token)
{
	(void)target;
	if (!size || address > ATHRILL_ADDR_MAX || size > ATHRILL_ADDR_MAX - address) {
		return -1;
	}
	for (uint32 i = 0; i < MPU_CONFIG_REGION_NUM; i++) {
		MpuAddressRegionType *region = &mpu_address_map.map[i];
		if (region->size == 0) {
			registers[i].ops = ops;
			registers[i].instance = instance;
			region->start = (uint32)address;
			region->size = (uint32)size;
			region->type = DEVICE;
			region->mask = MPU_ADDRESS_REGION_MASK_ALL;
			region->permission = MPU_ADDRESS_REGION_PERM_ALL;
			region->data = (uint8 *)&registers[i];
			region->ops = &region_ops;
			token->value = i;
			return 0;
		}
	}
	return -1;
}

static void unregister_mmio(void *target, AthrillDeviceMmioToken token)
{
	(void)target;
	mpu_address_map.map[token.value].size = 0;
}

/* PL011 needs an interrupt line even when the board only polls it. */
static sint32 resolve_irq(void *target, const AthrillDeviceSpecifier *spec, AthrillDeviceIrqLine *line)
{
	(void)target;
	if (spec->cell_count != 1U) {
		return -1;
	}
	line->value = spec->cells[0];
	return 0;
}

static sint32 set_irq(void *target, AthrillDeviceIrqLine line, std_bool asserted)
{
	(void)target;
	(void)line;
	(void)asserted;
	return 0;
}

static uint64 time_now(void *target)
{
	(void)target;
	return cpuemu_get_clock();
}

static uint64 frequency(void *target)
{
	(void)target;
	return (uint64)cpuemu_get_cpu_frequency() * 1000000U;
}

static sint32 console_write(void *target, uint32 channel, uint8 data)
{
	(void)target;
	return channel == 0U && dbg_serial_putchar(0, data) ? 0 : -1;
}

static const AthrillDeviceTargetOps target_ops = {
	.abi_major = ATHRILL_DEVICE_ABI_MAJOR,
	.abi_minor = ATHRILL_DEVICE_ABI_MINOR,
	.struct_size = sizeof(AthrillDeviceTargetOps),
	.mmio_register = register_mmio,
	.mmio_unregister = unregister_mmio,
	.irq_resolve = resolve_irq,
	.irq_set = set_irq,
	.time_now = time_now,
	.time_frequency_hz = frequency,
	.console_write = console_write,
	.end_batch = end_batch,
};

static void destroy(void)
{
	athrill_device_destroy(runtime);
}

void device_init(CpuType *cpu, DeviceClockType *clock)
{
	static const char *const compatible[] = { "arm,arm926ej-s", "arm,versatile-vic" };
	char *path = NULL;
	(void)cpu;
	clock->clock = 0;
	clock->intclock = 0;
	clock->can_skip_clock = TRUE;
	clock->min_intr_interval = DEVICE_CLOCK_MAX_INTERVAL;
	clock->is_halt = FALSE;
	if (cpuemu_get_devcfg_string("DEVICE_CONFIG_DEVICE_TREE", &path) != STD_E_OK) {
		return;
	}
	AthrillDeviceBuildOptions options = {
		.dtb_path = path,
		.maximum_dtb_size = 16U * 1024U * 1024U,
		.target_compatibles = compatible,
		.target_compatible_count = sizeof(compatible) / sizeof(compatible[0]),
	};
	if (athrill_device_build(&options, &target_ops, cpu, &runtime) != 0) {
		fprintf(stderr, "ARM926: cannot build board from %s\n", path);
		exit(1);
	}
	atexit(destroy);
}

void device_reset(CpuType *cpu, DeviceClockType *clock)
{
	(void)cpu;
	clock->clock = 0;
	if (runtime != NULL && athrill_device_reset(runtime) != 0) {
		fprintf(stderr, "ARM926: device reset failed\n");
		exit(1);
	}
}

void device_supply_clock(DeviceClockType *clock)
{
	AthrillDeviceTickResult result;

	if (runtime == NULL) {
		return;
	}
	if (athrill_device_tick(runtime, clock->clock, &result) != 0) {
		fprintf(stderr, "ARM926: device tick failed\n");
		exit(1);
	}
	clock->can_skip_clock = result.can_skip;
	clock->min_intr_interval = result.next_event_interval;
}

void device_get_clock(DeviceClockType *clock)
{
	(void)clock;
}

void device_raise_int(uint16 intno)
{
	(void)intno;
}

int intc_raise_intr(uint32 intno)
{
	(void)intno;
	return STD_E_INVALID;
}

Std_ReturnType dbg_serial_in(uint8 channel, uint8 data)
{
	if (runtime == NULL || channel != 0U) {
		return STD_E_INVALID;
	}
	return athrill_device_console_input(runtime, channel, data) == 0 ? STD_E_OK : STD_E_LIMIT;
}

std_bool dbg_serial_getchar(uint8 channel, uint8 *data)
{
	(void)channel;
	(void)data;
	return FALSE;
}

std_bool dbg_serial_putchar(uint8 channel, uint8 data)
{
	FILE *output = channel == 0U ? stdout : stderr;

	if (fputc(data, output) == EOF) {
		return FALSE;
	}
	if (data == '\n') {
		fflush(output);
	}
	return TRUE;
}

std_bool dbg_serial_getchar_file(uint8 channel, uint8 *data)
{
	return dbg_serial_getchar(channel, data);
}

std_bool dbg_serial_putchar_file(uint8 channel, uint8 data)
{
	return dbg_serial_putchar(channel, data);
}

void dbg_serial_flush_file(uint8 channel)
{
	fflush(channel == 0U ? stdout : stderr);
}
