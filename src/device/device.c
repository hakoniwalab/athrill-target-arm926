#include "device.h"
#include "device_host.h"
#include "device_tree.h"
#include "arm_exec.h"
#include "concrete_executor/target/dbg_target_serial.h"
#include "cpuemu_ops.h"
#include "machine/machine_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ARM926_TRACE
#include "trace.h"
#endif

static void destroy(void)
{
#ifdef ARM926_TRACE
	arm926_trace_finish();
#endif
	arm926_device_tree_destroy(&virtual_cpu.target_state.device);
	arm926_host_destroy(&virtual_cpu);
	arm926_clear_cache(&virtual_cpu.cores[0].core);
}

#ifdef ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE
int target_machine_validate_config(void *machine, void *process_state_plugin)
{
	(void)machine;
	(void)process_state_plugin;
	return 0;
}

void target_machine_finish(void)
{
	athrill_device_finish(virtual_cpu.target_state.device.runtime);
}

void target_machine_destroy(void)
{
	destroy();
}
#endif

void device_init(CpuType *cpu, DeviceClockType *clock)
{
	TargetDeviceState *device = &cpu->target_state.device;
	uint32 enabled;

	/* The core has read the explicit settings by the time devices start. */
	if (cpu->cores[0].core.spin_enabled &&
		cpuemu_get_devcfg_value("DEVICE_CONFIG_SPIN_HALT", &enabled) != STD_E_OK &&
		cpuemu_get_devcfg_value("DEVICE_CONFIG_ARM_SPIN_HALT", &enabled) != STD_E_OK) {
		cpu->halt.spin_halt = TRUE;
	}

	arm926_host_init(cpu);
#ifdef ARM926_TRACE
	arm926_trace_init();
#endif
	clock->target_device = device;
	clock->clock = 0;
	clock->intclock = 0;
	clock->can_skip_clock = TRUE;
	clock->min_intr_interval = DEVICE_CLOCK_MAX_INTERVAL;
	clock->is_halt = FALSE;
	if (arm926_is_process()) {
		atexit(destroy);
	}
	arm926_device_tree_build(cpu);
}

void device_reset(CpuType *cpu, DeviceClockType *clock)
{
	TargetDeviceState *device = &cpu->target_state.device;

	clock->clock = 0;
	device->failed = FALSE;
	if (device->aintc_node != 0U) {
		athrill_aintc_reset(&device->aintc);
		arm926_update_interrupts(cpu);
	}
	if (device->runtime != NULL && athrill_device_reset(device->runtime) != 0) {
		arm926_device_tree_fail(device, "device reset failed");
	}
}

void device_supply_clock(DeviceClockType *clock)
{
	arm926_device_tree_tick(clock);
}

static void numbers_state(DeviceNumber *numbers, const AthrillStateIo *io)
{
	uint32 count = 0;
	while (count < DEVICE_NUMBERS_MAX && numbers[count].key[0]) {
		count++;
	}
	uint32 saved = io->value(io->context, "numbers", ATHRILL_STATE_TYPE_U32, &count, DEVICE_NUMBERS_MAX);
	DeviceNumber checked[DEVICE_NUMBERS_MAX];
	for (uint32 i = 0; i < saved; i++) {
		DeviceNumber *number = &checked[i];
		for (uint32 j = 0; j < sizeof(number->key); j++) {
			number->key[j] = (char)io->value(io->context, "key", ATHRILL_STATE_TYPE_U8,
				&numbers[i].key[j], UINT8_MAX);
		}
		for (uint32 j = 0; j < sizeof(number->text); j++) {
			number->text[j] = (char)io->value(io->context, "text", ATHRILL_STATE_TYPE_U8,
				&numbers[i].text[j], UINT8_MAX);
		}
		if (io->mode == ATHRILL_STATE_CHECK) {
			if (!number->key[0] || !memchr(number->key, 0, sizeof(number->key)) ||
				!memchr(number->text, 0, sizeof(number->text))) {
				io->refuse(io->context, "invalid cached setting");
				continue;
			}
			uint32 value;
			char text[sizeof(number->text)];
			if (cpuemu_get_devcfg_value(number->key, &value) != STD_E_OK ||
				snprintf(text, sizeof(text), "%u", value) < 0 || strcmp(number->text, text) ||
				(numbers[i].key[0] && strcmp(number->key, numbers[i].key))) {
				io->refuse(io->context, "cached setting differs");
			}
			for (uint32 j = 0; j < i; j++) {
				if (memcmp(checked[j].key, number->key, sizeof(number->key)) == 0) {
					io->refuse(io->context, "duplicate cached setting");
				}
			}
		}
	}
}

void target_cpu_state(const AthrillStateParts *parts)
{
	CpuType *cpu = &virtual_cpu;
	TargetDeviceState *device = &cpu->target_state.device;
	TargetCoreType *core = &cpu->cores[0].core;
	if (parts->mode == ATHRILL_STATE_LOADED) {
		cpu->current_core = &cpu->cores[0];
		arm926_bind_tlbs(core, &mpu_address_map, &device->bindings, parts);
		return;
	}
	const AthrillStateIo *io = parts->begin(parts->context, "cpu", "", "arm926", 1);
	if (io) {
		arm926_core_state(core, &mpu_address_map, &device->bindings, io);
		numbers_state(device->numbers, io);
		parts->end(parts->context);
	}
}

static void aintc_state(AthrillAintc *c, const AthrillStateIo *io)
{
	for (uint32 i = 0; i < 4; i++) {
		uint32 limit = i == 3 ? 31U : UINT32_MAX;
		ATHRILL_STATE_U32(io, c, raw[i], limit);
		ATHRILL_STATE_U32(io, c, enabled[i], limit);
		ATHRILL_STATE_U32(io, c, levels[i], limit);
	}
	for (uint32 i = 0; i < ATHRILL_AINTC_LINES; i++) {
		ATHRILL_STATE_U8(io, c, channel[i], ATHRILL_AINTC_CHANNELS - 1U);
	}
	if (ATHRILL_STATE_U32(io, c, control, 0x1cU) & 3U) {
		io->refuse(io->context, "invalid AINTC control");
	}
	ATHRILL_STATE_U32(io, c, global_enable, 1U);
	ATHRILL_STATE_U32(io, c, host_enable, 3U);
	ATHRILL_STATE_U32(io, c, vector_base, UINT32_MAX);
	ATHRILL_STATE_U32(io, c, vector_size, 255U);
	ATHRILL_STATE_U32(io, c, vector_null, UINT32_MAX);
	for (uint32 i = 0; i < 3; i++) {
		if (ATHRILL_STATE_U32(io, c, nesting[i], 0x800001ffU) & ~0x800001ffU) {
			io->refuse(io->context, "invalid AINTC nesting");
		}
	}
	for (uint32 i = 0; i < 2; i++) {
		ATHRILL_STATE_U8(io, c, held[i], 1U);
		uint32 pending = ATHRILL_STATE_U32(io, c, pending[i], 0x80000000U);
		uint32 held = ATHRILL_STATE_U32(io, c, held_index[i], 0x80000000U);
		if ((pending >= ATHRILL_AINTC_LINES && pending != 0x80000000U) ||
			(held >= ATHRILL_AINTC_LINES && held != 0x80000000U)) {
			io->refuse(io->context, "invalid AINTC index");
		}
		ATHRILL_STATE_U32(io, c, held_vector[i], UINT32_MAX);
	}
}

void target_device_state(const AthrillStateParts *parts)
{
	TargetDeviceState *device = &virtual_cpu.target_state.device;
	if (device->aintc_node) {
		const AthrillStateIo *io = parts->begin(parts->context, "interrupts", "", "ti,cp-intc", 1);
		if (io) {
			aintc_state(&device->aintc, io);
			parts->end(parts->context);
		}
	}
#ifdef ARM926_TRACE
	const AthrillStateIo *io = parts->begin(parts->context, "trace", "", "arm926", 1);
	if (io) {
		Arm926Trace *trace = &device->trace;
		ATHRILL_STATE_U64(io, trace, hash);
		ATHRILL_STATE_U64(io, trace, writes);
		ATHRILL_STATE_U64(io, trace, interrupts);
		ATHRILL_STATE_U64(io, trace, wait_clocks);
		parts->end(parts->context);
	}
#endif
	if (device->runtime) {
		athrill_device_state(device->runtime, parts);
	}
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
	AthrillDeviceRuntime *runtime = virtual_cpu.target_state.device.runtime;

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
	return athrill_machine_console_write(athrill_current_thread_machine(), channel, data) == 0;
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
