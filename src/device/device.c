#include "device.h"
#include "device_host.h"
#include "device_tree.h"
#include "arm_exec.h"
#include "concrete_executor/target/dbg_target_serial.h"
#include "cpuemu_ops.h"
#include <stdio.h>
#include <stdlib.h>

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
