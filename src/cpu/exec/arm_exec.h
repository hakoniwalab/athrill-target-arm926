#ifndef ATHRILL_ARM926_EXEC_H
#define ATHRILL_ARM926_EXEC_H

#include "target_cpu.h"
#include "arm_decode.h"

typedef Std_ReturnType (*AArch32Executor)(TargetCoreType *core, uint32 insn);
extern const AArch32Executor arm_executors[ARM_ID_NUM];

void arm926_reset(TargetCoreType *core);
void arm926_clear_cache(TargetCoreType *core);
Std_ReturnType arm926_clock(TargetCoreType *core, uint64 clock);
Std_ReturnType arm926_step(TargetCoreType *core);
void arm926_wait_step(TargetCoreType *core, uint32 pc, uint32 insn);
Std_ReturnType arm926_change_mode(TargetCoreType *core, uint32 mode);
Std_ReturnType arm926_mrs(TargetCoreType *core, uint32 rd, bool saved);
Std_ReturnType arm926_msr(TargetCoreType *core, bool saved, uint32 mask, uint32 value);
Std_ReturnType arm926_multiple(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_svc(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_bkpt(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_udf(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_coprocessor(TargetCoreType *core, uint32 insn);
void arm926_invalidate(TargetCoreType *core, uint32 selection, bool by_address, uint32 address);
void arm926_set_interrupt(TargetCoreType *core, bool fiq, bool asserted);
bool arm926_pending(const TargetCoreType *core);
Std_ReturnType arm926_execute(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_access_miss(TargetCoreType *core, Arm926TlbEntry *entry, uint32 address,
	uint32 size, uint32 *value, ArmV5Access access, bool user);

static inline Std_ReturnType arm926_transfer(uint8 *host, uint32 size, uint32 *value, ArmV5Access access)
{
	if (access == ARM_V5_WRITE) {
		memcpy(host, value, size);
	}
	else {
		*value = 0;
		memcpy(value, host, size);
	}
	return STD_E_OK;
}

static inline Std_ReturnType arm926_access(TargetCoreType *core, uint32 address, uint32 size, uint32 *value,
	ArmV5Access access, bool user)
{
	Arm926TlbEntry *table = access == ARM_V5_EXECUTE ? core->instruction_tlb : core->data_tlb;
	Arm926TlbEntry *entry = &table[(address >> 10U) % ARM926_TLB_SLOTS];

	if (access == ARM_V5_READ) {
		core->wait.last_load = core->state.r[15];
	}
	else if (access == ARM_V5_WRITE) {
		core->wait.last_load = UINT32_MAX;
	}
	/* Include the alignment bits in the comparison only when A is set. */
	uint32 mask = ~ARM926_TLB_MASK;
	if (core->state.sctlr & SCTLR_ALIGNMENT) {
		mask |= size - 1U;
	}
	if (entry->tags[user][access] == (address & mask)) {
		uint32 offset = (address & ARM926_TLB_MASK) & ~(size - 1U);

		return arm926_transfer(entry->host + offset, size, value, access);
	}
	return arm926_access_miss(core, entry, address, size, value, access, user);
}

uint8 *arm926_window(TargetCoreType *core, uint32 physical, uint32 size, bool write);
Std_ReturnType arm926_read(TargetCoreType *core, uint32 address, uint32 size, uint32 *value);
Std_ReturnType arm926_write(TargetCoreType *core, uint32 address, uint32 size, uint32 value);

#endif
