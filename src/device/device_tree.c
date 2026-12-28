#include "device_tree.h"
#include "device_host.h"
#include "cpuemu_ops.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void arm926_device_tree_fail(TargetDeviceState *device, const char *reason)
{
	if (device->failed) {
		return;
	}
	printf("ERROR: DEVICE_CONFIG_DEVICE_TREE: %s\n", reason);
	(void)fflush(stdout);
	if (arm926_is_process()) {
		exit(1);
	}
	device->failed = TRUE;
}

void arm926_device_tree_destroy(TargetDeviceState *device)
{
	athrill_device_destroy(device->runtime);
	device->runtime = NULL;
	for (uint32 i = 0; i < ARM926_PLUGINS_MAX; i++) {
		free(device->plugins[i]);
		device->plugins[i] = NULL;
	}
}

/* The configuration's words cannot have a comma: it is written as %2C. */
static void decode_commas(char *text)
{
	char *code = strstr(text, "%2C");

	while (code != NULL) {
		*code = ',';
		memmove(code + 1, code + 3, strlen(code + 3) + 1U);
		code = strstr(code, "%2C");
	}
}

/* Models in libraries: DEVICE_CONFIG_DEVICE_PLUGIN_<n> <compatible>=<path>, from 0 without a gap */
static uint32 find_plugins(TargetDeviceState *device, AthrillDevicePluginPath *plugins)
{
	char key[64];
	char *mapping = NULL;
	uint32 i;

	for (i = 0; i < ARM926_PLUGINS_MAX; i++) {
		char *path;

		(void)snprintf(key, sizeof(key), "DEVICE_CONFIG_DEVICE_PLUGIN_%u", i);
		if (cpuemu_get_devcfg_string(key, &mapping) != STD_E_OK) {
			break;
		}
		mapping = strdup(mapping);
		device->plugins[i] = mapping;
		path = (mapping != NULL) ? strchr(mapping, '=') : NULL;
		if (path == NULL || path == mapping || path[1] == '\0') {
			arm926_device_tree_fail(device, "DEVICE_CONFIG_DEVICE_PLUGIN_<n> needs <compatible>=<path of the library>");
			break;
		}
		*path = '\0';
		decode_commas(mapping);
		plugins[i].compatible = mapping;
		plugins[i].library_path = path + 1;
	}
	return i;
}

void arm926_device_tree_build(CpuType *cpu)
{
	TargetDeviceState *device = &cpu->target_state.device;
	AthrillDevicePluginPath plugins[ARM926_PLUGINS_MAX];
	char *path = NULL;
	uint32 enabled;

	if (cpuemu_get_devcfg_string("DEVICE_CONFIG_DEVICE_TREE", &path) != STD_E_OK) {
		return;
	}
	AthrillMachineDeviceBus bus = athrill_machine_device_bus(athrill_current_thread_machine());
	AthrillDeviceHostValue tick_skip = { ATHRILL_DEVICE_TICK_SKIP_HOST_VALUE, "1" };
	enabled = cpu->cores[0].core.spin_enabled;
	(void)cpuemu_get_devcfg_value(ATHRILL_DEVICE_TICK_SKIP_HOST_VALUE, &enabled);
	AthrillDeviceBuildOptions options = {
		.dtb_path = path,
		.plugins = plugins,
		.plugin_count = find_plugins(device, plugins),
		.maximum_dtb_size = 16U * 1024U * 1024U,
		.host_values = &tick_skip,
		.host_value_count = enabled == 1U,
		.bus = { bus.ops, bus.bus, bus.machine },
	};
	if (device->failed) {
		return;
	}
	if (athrill_device_build(&options, &arm926_target_ops, cpu, &device->runtime) != 0) {
		arm926_device_tree_fail(device, "the board could not be built");
	}
}

void arm926_device_tree_tick(DeviceClockType *clock)
{
	TargetDeviceState *device = clock->target_device;
	AthrillDeviceTickResult result;

	if (device->runtime == NULL) {
		return;
	}
	if (athrill_device_tick(device->runtime, clock->clock, &result) != 0) {
		if (!arm926_host_stop_requested()) {
			arm926_device_tree_fail(device, "a device's tick failed");
		}
		return;
	}
	clock->can_skip_clock = result.can_skip;
	clock->min_intr_interval = result.next_event_interval;
	if (clock->min_intr_interval != DEVICE_CLOCK_MAX_INTERVAL) {
		uint64 remaining = cpuemu_get_cpu_end_clock() - clock->clock;

		if (clock->min_intr_interval > remaining) {
			clock->min_intr_interval = remaining;
		}
	}
}
