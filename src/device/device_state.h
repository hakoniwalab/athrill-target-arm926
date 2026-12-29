#ifndef ATHRILL_ARM926_DEVICE_STATE_H
#define ATHRILL_ARM926_DEVICE_STATE_H

#include "std_types.h"
#include "athrill_device_if.h"
#include "athrill_aintc.h"
#include "mpu_config.h"
#include "mpu_types.h"
#include "athrill_machine_thread.h"
#include "arm_state.h"

struct AthrillDeviceMmioOps;
struct AthrillDeviceRuntime;

typedef struct {
	const struct AthrillDeviceMmioOps *ops;
	void *instance;
} DeviceRegisters;

#define DEVICE_NUMBERS_MAX 16U
#define ARM926_PLUGINS_MAX 8U

/* The text of a configuration value that Athrill keeps as a number. */
typedef struct {
	char key[48];
	char text[11];
} DeviceNumber;

/* The trace build records events separately for each machine. */
typedef struct {
	uint64 hash;
	uint64 writes;
	uint64 interrupts;
	uint64 wait_clocks;
} Arm926Trace;

typedef struct TargetDeviceState {
	AthrillDeviceNodeId cpu_node;
	AthrillDeviceNodeId aintc_node;
	AthrillAintc aintc;
	uint32 aintc_base;
	AthrillDeviceMmioToken aintc_token;
	std_bool failed;
	struct AthrillDeviceRuntime *runtime;
	MpuAddressRegionOperationType region_ops;
	DeviceRegisters registers[MPU_CONFIG_REGION_NUM];
	DeviceNumber numbers[DEVICE_NUMBERS_MAX];
	char machine_index[11];
	char *plugins[ARM926_PLUGINS_MAX];
	Arm926Trace trace;
	Arm926TlbBindings bindings;
} TargetDeviceState;

typedef struct {
	TargetDeviceState device;
} TargetCpuStateType;

static inline std_bool arm926_is_process(void)
{
#ifdef ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE
	return athrill_machine_is_process(athrill_current_thread_machine()) != 0;
#else
	return TRUE;
#endif
}

#endif
