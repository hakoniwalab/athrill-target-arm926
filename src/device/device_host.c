#include "device_host.h"
#include "arm_exec.h"
#include "target_console_input.h"
#include "concrete_executor/target/dbg_target_serial.h"
#include "cpuemu_ops.h"
#include "mpu.h"
#include "mpu_ops.h"
#include "machine/machine_state.h"
#include <stdio.h>
#include <string.h>

#ifdef ARM926_TRACE
#include "trace.h"
#endif

ATHRILL_MPU_MAP_DEFINITION;

static void end_batch(void *target)
{
	CpuType *cpu = target;

	cpu->cores[0].core.device_accessed = TRUE;
}

static void stable_read(void *target)
{
	CpuType *cpu = target;

	cpu->cores[0].core.stable_read = TRUE;
}

static Std_ReturnType read_register(MpuAddressRegionType *region, uint32 address, uint32 size, uint32 *value)
{
	const DeviceRegisters *device = (const DeviceRegisters *)region->data;
	uint64 data = 0;

	if (device->ops->read(device->instance, address, size, &data) != 0) {
		return STD_E_SEGV;
	}
	*value = (uint32)data;
	return STD_E_OK;
}

static Std_ReturnType write_register(MpuAddressRegionType *region, uint32 address, uint32 size, uint32 value)
{
	const DeviceRegisters *device = (const DeviceRegisters *)region->data;

#ifdef ARM926_TRACE
	arm926_trace_write(address, size, value);
#endif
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

static const MpuAddressRegionOperationType region_ops = {
	.get_data8 = get8, .get_data16 = get16, .get_data32 = get32,
	.put_data8 = put8, .put_data16 = put16, .put_data32 = put32,
	.get_pointer = get_pointer,
};

static sint32 register_mmio(void *target, uint64 address, uint64 size, const AthrillDeviceMmioOps *ops,
	void *instance, AthrillDeviceMmioToken *token)
{
	CpuType *cpu = target;
	DeviceRegisters *registers = cpu->target_state.device.registers;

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
			region->ops = &cpu->target_state.device.region_ops;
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

void arm926_update_interrupts(CpuType *cpu)
{
	const AthrillAintc *controller = &cpu->target_state.device.aintc;
	TargetCoreType *core = &cpu->cores[0].core;

	arm926_set_interrupt(core, FALSE, athrill_aintc_irq(controller));
	arm926_set_interrupt(core, TRUE, athrill_aintc_fiq(controller));
}

static sint32 read_aintc(void *instance, uint64 address, uint32 size, uint64 *value)
{
	CpuType *cpu = instance;
	TargetDeviceState *device = &cpu->target_state.device;

	*value = athrill_aintc_read(&device->aintc, (uint32)address - device->aintc_base, size);
	/* Reading the priority registers can suppress further interrupts. */
	arm926_update_interrupts(cpu);
	return 0;
}

static sint32 write_aintc(void *instance, uint64 address, uint32 size, uint64 value)
{
	CpuType *cpu = instance;
	TargetDeviceState *device = &cpu->target_state.device;

	athrill_aintc_write(&device->aintc, (uint32)address - device->aintc_base, size, (uint32)value);
	arm926_update_interrupts(cpu);
	return 0;
}

static const AthrillDeviceMmioOps aintc_ops = {
	.abi_major = ATHRILL_DEVICE_ABI_MAJOR,
	.abi_minor = ATHRILL_DEVICE_ABI_MINOR,
	.struct_size = sizeof(AthrillDeviceMmioOps),
	.read = read_aintc,
	.write = write_aintc,
};

static std_bool register_aintc(CpuType *cpu, const AthrillDeviceNode *node)
{
	TargetDeviceState *device = &cpu->target_state.device;
	uint32 size;
	uint32 extra;

	/* Target nodes have no decoded model windows. AM1808 uses one cell
	 * each for the physical address and size at the root. */
	if (device->aintc_node != 0U ||
		node->ops->get_u32(node->context, "reg", 0, &device->aintc_base) != 0 ||
		node->ops->get_u32(node->context, "reg", 1, &size) != 0 ||
		node->ops->get_u32(node->context, "reg", 2, &extra) == 0 ||
		register_mmio(cpu, device->aintc_base, size, &aintc_ops, cpu, &device->aintc_token) != 0) {
		fprintf(stderr, "ARM926: cannot register ti,cp-intc at %s\n", node->path);
		return FALSE;
	}
	device->aintc_node = node->id;
	athrill_aintc_reset(&device->aintc);
	return TRUE;
}

static std_bool owns_node(void *target, const AthrillDeviceNode *node)
{
	CpuType *cpu = target;
	const char *type;
	const void *property;
	uint32 size;

	if (node->ops->get_string(node->context, "device_type", 0, &type) == 0 &&
		strcmp(type, "cpu") == 0) {
		cpu->target_state.device.cpu_node = node->id;
		return TRUE;
	}
	if (node->ops->get_property(node->context, "interrupt-controller", &property, &size) != 0) {
		return FALSE;
	}
	for (uint32 i = 0; node->ops->get_string(node->context, "compatible", i, &type) == 0; i++) {
		if (strcmp(type, "ti,cp-intc") == 0) {
			return register_aintc(cpu, node);
		}
	}
	/* The polled VersatilePB board has a structural interrupt parent. */
	return TRUE;
}

static sint32 resolve_irq(void *target, const AthrillDeviceSpecifier *spec, AthrillDeviceIrqLine *line)
{
	CpuType *cpu = target;
	uint32 provider = spec->provider;

	if (spec->cell_count != 1U) {
		return -1;
	}
	if (provider == cpu->target_state.device.aintc_node && provider != 0U) {
		if (spec->cells[0] >= ATHRILL_AINTC_LINES) {
			return -1;
		}
	}
	else if (provider == cpu->target_state.device.cpu_node ||
		(spec->provider_compatible && strcmp(spec->provider_compatible, "arm,arm926ej-s") == 0)) {
		if (spec->cells[0] > 1U) {
			return -1;
		}
		provider = 0;
	}
	line->value = ((uint64)provider << 32U) | spec->cells[0];
	return 0;
}

static sint32 set_irq(void *target, AthrillDeviceIrqLine line, std_bool asserted)
{
	CpuType *cpu = target;
	uint32 provider = (uint32)(line.value >> 32U);
	uint32 input = (uint32)line.value;

	if (provider == 0U) {
		arm926_set_interrupt(&cpu->cores[0].core, input == 1U, asserted);
		return 0;
	}
	if (provider == cpu->target_state.device.aintc_node) {
		athrill_aintc_set_line(&cpu->target_state.device.aintc, input, asserted);
		arm926_update_interrupts(cpu);
	}
	return 0;
}

static std_bool irq_is_active(void *target, AthrillDeviceIrqLine line)
{
	CpuType *cpu = target;
	TargetDeviceState *device = &cpu->target_state.device;
	uint32 input = (uint32)line.value;

	if (device->aintc_node != 0U && (line.value >> 32U) == device->aintc_node &&
		input < ATHRILL_AINTC_LINES) {
		return (device->aintc.levels[input / 32U] & (1U << (input % 32U))) != 0;
	}
	if (line.value > 1U) {
		return FALSE;
	}
	return line.value == 0 ? cpu->cores[0].core.irq : cpu->cores[0].core.fiq;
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

/* DMA of a device model: one access of 1, 2 or 4 bytes, as by the CPU. */
static sint32 memory_read(void *target, uint64 address, void *data, uint32 size)
{
	TargetCoreType *core = &((CpuType *)target)->cores[0].core;
	uint8 *host = arm926_window(core, (uint32)address, size, FALSE);
	uint32 value = 0;

	if (host != NULL) {
		memcpy(data, host, size);
		return 0;
	}
	if (size > sizeof(value) || arm926_read(core, (uint32)address, size, &value) != STD_E_OK) {
		return -1;
	}
	memcpy(data, &value, size);
	return 0;
}

static sint32 memory_write(void *target, uint64 address, const void *data, uint32 size)
{
	TargetCoreType *core = &((CpuType *)target)->cores[0].core;
	uint8 *host = arm926_window(core, (uint32)address, size, TRUE);
	uint32 value = 0;

	if (host != NULL) {
		memcpy(host, data, size);
		return 0;
	}
	if (size > sizeof(value)) {
		return -1;
	}
	memcpy(&value, data, size);
	return arm926_write(core, (uint32)address, size, value) == STD_E_OK ? 0 : -1;
}

/* The models need the text to stay, even when Athrill keeps a number. */
static sint32 number_as_text(DeviceNumber *numbers, const char *key, const char **value)
{
	uint32 number;

	if (cpuemu_get_devcfg_value(key, &number) != STD_E_OK || strlen(key) >= sizeof(numbers[0].key)) {
		return -1;
	}
	for (uint32 i = 0; i < DEVICE_NUMBERS_MAX; i++) {
		if (numbers[i].key[0] == '\0' || strcmp(numbers[i].key, key) == 0) {
			snprintf(numbers[i].key, sizeof(numbers[i].key), "%s", key);
			snprintf(numbers[i].text, sizeof(numbers[i].text), "%u", number);
			*value = numbers[i].text;
			return 0;
		}
	}
	return -1;
}

std_bool arm926_host_stop_requested(void)
{
#ifdef ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE
	return athrill_machine_stop_requested(athrill_current_thread_machine()) != 0;
#else
	return FALSE;
#endif
}

static sint32 host_value(void *target, const char *name, const char **value)
{
	CpuType *cpu = target;
	char *text = NULL;

	if (strcmp(name, ATHRILL_DEVICE_INDEPENDENT_HOST_VALUE) == 0) {
		*value = arm926_is_process() ? "0" : "1";
		return 0;
	}
	if (strcmp(name, ATHRILL_DEVICE_STOP_REQUESTED_HOST_VALUE) == 0) {
		*value = arm926_host_stop_requested() ? "1" : "0";
		return 0;
	}
	if (strcmp(name, ATHRILL_DEVICE_MACHINE_INDEX_HOST_VALUE) == 0) {
		*value = cpu->target_state.device.machine_index;
		return 0;
	}
	if (cpuemu_get_devcfg_string(name, &text) == STD_E_OK) {
		*value = text;
		return 0;
	}
	return number_as_text(cpu->target_state.device.numbers, name, value);
}

static sint32 console_write(void *target, uint32 channel, uint8 data)
{
	(void)target;
	return channel == 0U && dbg_serial_putchar(0, data) ? 0 : -1;
}

static std_bool console_read(void *target, uint32 channel, uint64 since, uint8 *data)
{
	(void)target;
	return channel == 0U && cpuemu_console_input_read(since, data);
}

std_bool target_console_input_supported(void)
{
	return virtual_cpu.target_state.device.runtime != NULL;
}

void target_console_input_arrived(void)
{
	(void)athrill_device_console_arrived(virtual_cpu.target_state.device.runtime, 0U);
}

static const char *changes_directory(void *target)
{
	(void)target;
	return athrill_machine_changes_directory();
}

static std_bool restoring(void *target)
{
	(void)target;
	return athrill_machine_restoring();
}

const AthrillDeviceTargetOps arm926_target_ops = {
	.abi_major = ATHRILL_DEVICE_ABI_MAJOR,
	.abi_minor = ATHRILL_DEVICE_ABI_MINOR,
	.struct_size = sizeof(AthrillDeviceTargetOps),
	.mmio_register = register_mmio,
	.mmio_unregister = unregister_mmio,
	.irq_resolve = resolve_irq,
	.irq_set = set_irq,
	.irq_is_active = irq_is_active,
	.owns_node = owns_node,
	.time_now = time_now,
	.time_frequency_hz = frequency,
	.memory_read = memory_read,
	.memory_write = memory_write,
	.host_value = host_value,
	.console_write = console_write,
	.console_read = console_read,
	.end_batch = end_batch,
	.stable_read = stable_read,
	.restoring = restoring,
	.changes_directory = changes_directory,
};

void arm926_host_init(CpuType *cpu)
{
	TargetDeviceState *device = &cpu->target_state.device;

	device->region_ops = region_ops;
	(void)snprintf(device->machine_index, sizeof(device->machine_index), "%u",
		athrill_machine_index(athrill_current_thread_machine()));
}

void arm926_host_destroy(CpuType *cpu)
{
	TargetDeviceState *device = &cpu->target_state.device;

	if (device->aintc_node != 0U) {
		unregister_mmio(cpu, device->aintc_token);
		device->aintc_node = 0;
	}
}
