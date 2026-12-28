#ifndef ATHRILL_ARM926_DEVICE_TREE_H
#define ATHRILL_ARM926_DEVICE_TREE_H

#include "device.h"

void arm926_device_tree_build(CpuType *cpu);
void arm926_device_tree_destroy(TargetDeviceState *device);
void arm926_device_tree_tick(DeviceClockType *clock);
void arm926_device_tree_fail(TargetDeviceState *device, const char *reason);

#endif
