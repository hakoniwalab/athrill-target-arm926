#ifndef ATHRILL_ARM926_PROFILE_H
#define ATHRILL_ARM926_PROFILE_H

#include "arm_exec.h"
#include "std_errno.h"
#include "arm_common/arm_helpers.h"

static inline uint32 ArmR(const TargetCoreType *core, uint32 n)
{
	return core->r[n];
}

static inline void ArmRWrite(TargetCoreType *core, uint32 n, uint32 value)
{
	core->r[n] = value;
}

static inline uint32 ArmPC(const TargetCoreType *core)
{
	return core->r[15] + 8U;
}

#define ARM_PROFILE_PC_STORE
#define ARM926_STORED_PC_OFFSET 12U

static inline uint32 ArmPCStoreValue(const TargetCoreType *core)
{
	return core->r[15] + ARM926_STORED_PC_OFFSET;
}

static inline ArmInstrSet ArmCurrentInstrSet(const TargetCoreType *core)
{
	return (core->cpsr & ARM_THUMB) ? InstrSet_Thumb : InstrSet_ARM;
}

static inline uint32 ArmAPSR(const TargetCoreType *core)
{
	return core->cpsr & ARM_FLAGS;
}

static inline void ArmAPSRWrite(TargetCoreType *core, uint32 flags)
{
	core->cpsr = (core->cpsr & ~ARM_FLAGS) | (flags & ARM_FLAGS);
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
		core->cpsr |= ARM_THUMB;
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

static inline Std_ReturnType arm926_align(TargetCoreType *core, uint32 address, uint32 size)
{
	if ((core->sctlr & SCTLR_ALIGNMENT) && (address & (size - 1U))) {
		core->fault = "Alignment fault";
		core->fault_address = address;
		return STD_E_SEGV;
	}
	return STD_E_OK;
}

static inline Std_ReturnType ArmMemA_R(TargetCoreType *core, uint32 address, uint32 size, uint32 *value)
{
	Std_ReturnType err = arm926_align(core, address, size);

	if (err != STD_E_OK) {
		return err;
	}
	return arm926_read(address & ~(size - 1U), size, value);
}

#define ARM_PROFILE_ROTATE_WORD
static inline Std_ReturnType ArmMemU_R(TargetCoreType *core, uint32 address, uint32 size, uint32 *value)
{
	Std_ReturnType err = ArmMemA_R(core, address, size, value);

	if ((err == STD_E_OK) && (size == 4U) && (address & 3U)) {
		*value = ROR(*value, 8U * (address & 3U));
	}
	return err;
}

static inline Std_ReturnType ArmMemU_W(TargetCoreType *core, uint32 address, uint32 size, uint32 value)
{
	Std_ReturnType err = arm926_align(core, address, size);

	if (err != STD_E_OK) {
		return err;
	}
	return arm926_write(address & ~(size - 1U), size, value);
}

static inline Std_ReturnType ArmMemA_W(TargetCoreType *core, uint32 address, uint32 size, uint32 value)
{
	return ArmMemU_W(core, address, size, value);
}

/* The flat bus has no permissions yet. */
static inline Std_ReturnType ArmMemU_unpriv_R(TargetCoreType *core, uint32 address, uint32 size, uint32 *value)
{
	return ArmMemU_R(core, address, size, value);
}

static inline Std_ReturnType ArmMemU_unpriv_W(TargetCoreType *core, uint32 address, uint32 size, uint32 value)
{
	return ArmMemU_W(core, address, size, value);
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
