#ifndef ATHRILL_ARM926_DEVICE_HOST_H
#define ATHRILL_ARM926_DEVICE_HOST_H

#include "device.h"

extern const AthrillDeviceTargetOps arm926_target_ops;

void arm926_host_init(CpuType *cpu);
void arm926_host_destroy(CpuType *cpu);
void arm926_update_interrupts(CpuType *cpu);
std_bool arm926_host_stop_requested(void);

#endif
