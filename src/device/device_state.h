#ifndef ATHRILL_ARM926_DEVICE_STATE_H
#define ATHRILL_ARM926_DEVICE_STATE_H

#include "std_types.h"
#include "athrill_device_if.h"
#include "athrill_aintc.h"
#include "mpu_config.h"
#include "mpu_types.h"
#include "athrill_machine_thread.h"

struct AthrillDeviceMmioOps;
struct AthrillDeviceRuntime;

typedef struct {
	const struct AthrillDeviceMmioOps *ops;
	void *instance;
} DeviceRegisters;

#define DEVICE_NUMBERS_MAX 16U

/* The text of a configuration value that Athrill keeps as a number. */
typedef struct {
	char key[48];
	char text[11];
} DeviceNumber;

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
} TargetDeviceState;

typedef struct {
	TargetDeviceState device;
} TargetCpuStateType;

#endif
