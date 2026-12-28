#ifndef ATHRILL_ARM926_PROFILE_H
#define ATHRILL_ARM926_PROFILE_H

#include "arm_exec.h"
#include "std_errno.h"
#include "arm_common/arm_helpers.h"

static inline uint32 ArmR(const TargetCoreType *core, uint32 n)
{
	return core->state.r[n];
}

static inline void ArmRWrite(TargetCoreType *core, uint32 n, uint32 value)
{
	core->state.r[n] = value;
}

static inline uint32 ArmPC(const TargetCoreType *core)
{
	return core->state.r[15] + 8U;
}

#define ARM_PROFILE_PC_STORE
#define ARM926_STORED_PC_OFFSET 12U

static inline uint32 ArmPCStoreValue(const TargetCoreType *core)
{
	return core->state.r[15] + ARM926_STORED_PC_OFFSET;
}

static inline ArmInstrSet ArmCurrentInstrSet(const TargetCoreType *core)
{
	return (core->state.cpsr & ARM_THUMB) ? InstrSet_Thumb : InstrSet_ARM;
}

static inline uint32 ArmAPSR(const TargetCoreType *core)
{
	return core->state.cpsr & ARM_FLAGS;
}

static inline void ArmAPSRWrite(TargetCoreType *core, uint32 flags)
{
	core->state.cpsr = (core->state.cpsr & ~ARM_FLAGS) | (flags & ARM_FLAGS);
}

static inline Std_ReturnType ArmBranchWritePC(TargetCoreType *core, uint32 address)
{
	core->next_pc = address & ~3U;
	return STD_E_OK;
}

static inline Std_ReturnType ArmALUWritePC(TargetCoreType *core, uint32 address)
{
	return ArmBranchWritePC(core, address);
}

static inline Std_ReturnType ArmBXWritePC(TargetCoreType *core, uint32 address)
{
	if (address & 1U) {
		core->state.cpsr |= ARM_THUMB;
		core->next_pc = address & ~1U;
		core->fault = "Thumb execution is unavailable";
		core->fault_address = core->next_pc;
		return STD_E_EXEC;
	}
	return ArmBranchWritePC(core, address);
}

static inline Std_ReturnType ArmBLXWritePC(TargetCoreType *core, uint32 address)
{
	return ArmBXWritePC(core, address);
}

static inline Std_ReturnType ArmLoadWritePC(TargetCoreType *core, uint32 address)
{
	return ArmBXWritePC(core, address);
}

#define ARM_PROFILE_EXCEPTION_RETURN
Std_ReturnType ArmExceptionReturn(TargetCoreType *core, uint32 address);

static inline bool arm926_user(const TargetCoreType *core)
{
	return (core->state.cpsr & ARM_MODE_MASK) == ARM_USR;
}

static inline Std_ReturnType ArmMemA_R(TargetCoreType *core, uint32 address, uint32 size, uint32 *value)
{
	return arm926_access(core, address, size, value, ARM_V5_READ, arm926_user(core));
}

#define ARM_PROFILE_ROTATE_WORD
static inline Std_ReturnType arm926_load(TargetCoreType *core, uint32 address, uint32 size, uint32 *value, bool user)
{
	Std_ReturnType err = arm926_access(core, address, size, value, ARM_V5_READ, user);

	if ((err == STD_E_OK) && (size == 4U) && (address & 3U)) {
		*value = ROR(*value, 8U * (address & 3U));
	}
	return err;
}

static inline Std_ReturnType ArmMemU_R(TargetCoreType *core, uint32 address, uint32 size, uint32 *value)
{
	return arm926_load(core, address, size, value, arm926_user(core));
}

static inline Std_ReturnType ArmMemU_W(TargetCoreType *core, uint32 address, uint32 size, uint32 value)
{
	return arm926_access(core, address, size, &value, ARM_V5_WRITE, arm926_user(core));
}

static inline Std_ReturnType ArmMemA_W(TargetCoreType *core, uint32 address, uint32 size, uint32 value)
{
	return ArmMemU_W(core, address, size, value);
}

static inline Std_ReturnType ArmMemU_unpriv_R(TargetCoreType *core, uint32 address, uint32 size, uint32 *value)
{
	return arm926_load(core, address, size, value, TRUE);
}

static inline Std_ReturnType ArmMemU_unpriv_W(TargetCoreType *core, uint32 address, uint32 size, uint32 value)
{
	return arm926_access(core, address, size, &value, ARM_V5_WRITE, TRUE);
}

/* The shared multiply header also defines division, which has no A32
 * encoding on this core. */
static inline bool ArmIntegerZeroDivideTrappingEnabled(const TargetCoreType *core)
{
	(void)core;
	return FALSE;
}

static inline Std_ReturnType ArmGenerateIntegerZeroDivide(TargetCoreType *core)
{
	(void)core;
	return STD_E_DECODE;
}

#endif
