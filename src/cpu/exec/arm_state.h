#ifndef ATHRILL_ARM926_STATE_H
#define ATHRILL_ARM926_STATE_H

#include "target_cpu.h"
#include "mpu.h"

typedef struct {
	uint32 region[2][ARM926_TLB_SLOTS];
} Arm926TlbBindings;

void arm926_core_state(TargetCoreType *core, const MpuAddressMapType *map, Arm926TlbBindings *bindings,
	const AthrillStateIo *io);
void arm926_bind_tlbs(TargetCoreType *core, const MpuAddressMapType *map, const Arm926TlbBindings *bindings,
	const AthrillStateParts *parts);

#endif
