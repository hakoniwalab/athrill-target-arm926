#ifndef ATHRILL_ARM926_DEVICE_STATE_H
#define ATHRILL_ARM926_DEVICE_STATE_H

#include "std_types.h"
#include "athrill_device_if.h"
#include "mpu_config.h"
#include "mpu_types.h"
#include "athrill_machine_thread.h"

struct AthrillDeviceMmioOps;
struct AthrillDeviceRuntime;

typedef struct {
	const struct AthrillDeviceMmioOps *ops;
	void *instance;
} DeviceRegisters;

typedef struct TargetDeviceState {
	AthrillDeviceNodeId cpu_node;
	std_bool failed;
	struct AthrillDeviceRuntime *runtime;
	MpuAddressRegionOperationType region_ops;
	DeviceRegisters registers[MPU_CONFIG_REGION_NUM];
} TargetDeviceState;

typedef struct {
	TargetDeviceState device;
} TargetCpuStateType;

#endif
