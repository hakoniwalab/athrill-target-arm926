#include "arm_exec.h"
#include "arm_common/arm_v5_cp15.h"
#include "arm_common/arm_pseudo_multiple.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ARM926_TRACE
#include "trace.h"
#endif

typedef struct {
	uint32 insn;
	AArch32Executor execute;
} DecodedInstruction;

struct DecodePage {
	uint32 base;
	DecodedInstruction entries[ARM926_PAGE_SIZE / 4U];
};

void arm926_clear_cache(TargetCoreType *core)
{
	free(core->warnings);
	core->warnings = NULL;
	core->warning_count = 0;
	core->warning_capacity = 0;
	for (uint32 i = 0; i < ARM926_CACHE_SLOTS; i++) {
		free(core->pages[i]);
		core->pages[i] = NULL;
	}
}

void arm926_reset(TargetCoreType *core)
{
	bool spin_enabled = core->spin_enabled;

	arm926_clear_cache(core);
	memset(core, 0, sizeof(*core));
	core->spin_enabled = spin_enabled;
	core->state.cpsr = ARM_SVC | ARM_MASK_FIQ | ARM_MASK_IRQ;
	core->state.sctlr = SCTLR_RESET;
	arm926_invalidate(core, 3U, FALSE, 0);
}

Std_ReturnType arm926_change_mode(TargetCoreType *core, uint32 mode)
{
	if (arm_v5_bank(mode) == BANK_COUNT) {
		return STD_E_INVALID;
	}
	return arm_v5_write_cpsr(&core->state, (core->state.cpsr & ~ARM_MODE_MASK) | mode);
}

Std_ReturnType arm926_mrs(TargetCoreType *core, uint32 rd, bool saved)
{
	uint32 current = arm_v5_bank(core->state.cpsr & ARM_MODE_MASK);

	if (saved && current == BANK_USER) {
		return STD_E_INVALID;
	}
	core->state.r[rd] = saved ? core->state.spsr[current] : core->state.cpsr;
	return STD_E_OK;
}

Std_ReturnType arm926_msr(TargetCoreType *core, bool saved, uint32 mask, uint32 value)
{
	return arm_v5_msr(&core->state, saved, mask, value);
}

Std_ReturnType ArmExceptionReturn(TargetCoreType *core, uint32 address)
{
	uint32 current = arm_v5_bank(core->state.cpsr & ARM_MODE_MASK);

	if (current == BANK_USER || arm_v5_write_cpsr(&core->state, core->state.spsr[current]) != STD_E_OK) {
		return STD_E_INVALID;
	}
	if (core->state.cpsr & ARM_THUMB) {
		return ArmBXWritePC(core, address | 1U);
	}
	return ArmBranchWritePC(core, address);
}

/* The base comes from the current mode even when the list uses User registers. */
static Std_ReturnType user_transfer(TargetCoreType *core, const arm_ls_multiple_input_type *in,
	bool load, bool up, bool before, arm_ls_output_type *out)
{
	uint32 mode = core->state.cpsr & ARM_MODE_MASK;
	Std_ReturnType err;

	if (in->wback || mode == ARM_USR || mode == ARM_SYS) {
		return STD_E_INVALID;
	}
	arm926_change_mode(core, ARM_SYS);
	err = ArmMultipleTransfer(core, in, load, up, before, out);
	arm926_change_mode(core, mode);
	return err;
}

Std_ReturnType arm926_multiple(TargetCoreType *core, uint32 insn)
{
	arm_ls_multiple_input_type in = { .cond = ARM_COND_AL };
	arm_ls_output_type out;
	uint32 base = (insn >> 16U) & 15U;
	bool load = ARM_BIT(insn, 20U);
	bool up = ARM_BIT(insn, 23U);
	bool before = ARM_BIT(insn, 24U);

	in.registers = insn & 0xffffU;
	in.wback = ARM_BIT(insn, 21U);
	if (base == 15U || !in.registers || (in.wback && ARM_BIT(in.registers, base))) {
		return STD_E_INVALID;
	}
	ARM_SET_REG(core, &in, Rn, base);
	if (!load || !ARM_BIT(in.registers, 15U)) {
		return user_transfer(core, &in, load, up, before, &out);
	}
	if (arm_v5_bank(core->state.cpsr & ARM_MODE_MASK) == BANK_USER) {
		return STD_E_INVALID;
	}
	/* LDM with PC and ^ uses the SPSR for the state, not bit zero of PC. */
	in.exception_return = TRUE;
	return ArmMultipleTransfer(core, &in, TRUE, up, before, &out);
}

Std_ReturnType arm926_svc(TargetCoreType *core, uint32 insn)
{
	core->exception = ARM_V5_SVC;
	core->fault = "SVC";
	core->fault_address = insn & 0xffffffU;
	return STD_E_EXEC;
}

Std_ReturnType arm926_bkpt(TargetCoreType *core, uint32 insn)
{
	core->exception = ARM_V5_PREFETCH_ABORT;
	core->fault = "BKPT";
	core->fault_address = ((insn >> 4U) & 0xfff0U) | (insn & 15U);
	return STD_E_EXEC;
}

Std_ReturnType arm926_udf(TargetCoreType *core, uint32 insn)
{
	(void)core;
	(void)insn;
	return STD_E_DECODE;
}

Std_ReturnType arm926_coprocessor(TargetCoreType *core, uint32 insn)
{
	uint32 rd = (insn >> 12U) & 15U;
	uint32 value = core->state.r[rd];
	ArmV5Cp15Action action = arm_v5_cp15(&core->state, insn, &value);

	switch (action) {
	case ARM_V5_CP15_UNDEFINED:
		return STD_E_DECODE;
	case ARM_V5_CP15_PID:
		core->fault = "Nonzero FCSE PID is unavailable";
		return STD_E_EXEC;
	case ARM_V5_CP15_WAIT:
		core->is_halt = !core->irq && !core->fiq;
		break;
	case ARM_V5_CP15_INVALIDATE:
		if (((insn >> 16U) & 15U) == 8U) {
			arm926_invalidate(core, insn & 3U, (insn & 0x20U) != 0, value);
		}
		else {
			arm926_invalidate(core, 3U, FALSE, 0);
		}
		break;
	case ARM_V5_CP15_OK:
		if (ARM_BIT(insn, 20U)) {
			if (rd == 15U) {
				core->state.cpsr = (core->state.cpsr & 0x0fffffffU) | (value & 0xf0000000U);
			}
			else {
				core->state.r[rd] = value;
			}
		}
		break;
	}
	return STD_E_OK;
}

static AArch32Executor decode(uint32 insn)
{
	ArmId id = arm_decode32(insn);

	return id == ARM_UNDEFINED ? arm926_udf : arm_executors[id];
}

static AArch32Executor find_executor(TargetCoreType *core, uint32 pc, uint32 insn)
{
	uint32 base = pc & ~(ARM926_PAGE_SIZE - 1U);
	uint32 slot = (pc / ARM926_PAGE_SIZE) % ARM926_CACHE_SLOTS;
	struct DecodePage *page = core->pages[slot];

	if (page == NULL) {
		page = calloc(1, sizeof(*page));
		if (page == NULL) {
			return decode(insn);
		}
		core->pages[slot] = page;
	}
	if (page->base != base) {
		memset(page->entries, 0, sizeof(page->entries));
		page->base = base;
	}
	DecodedInstruction *entry = &page->entries[(pc - base) / 4U];
	if (entry->execute == NULL || entry->insn != insn) {
		entry->insn = insn;
		entry->execute = decode(insn);
	}
	return entry->execute;
}

void arm926_set_interrupt(TargetCoreType *core, bool fiq, bool asserted)
{
	if (fiq) {
		core->fiq = asserted;
	}
	else {
		core->irq = asserted;
	}
}

bool arm926_pending(const TargetCoreType *core)
{
	return (core->fiq && !(core->state.cpsr & ARM_MASK_FIQ)) ||
		(core->irq && !(core->state.cpsr & ARM_MASK_IRQ));
}

static void enter(TargetCoreType *core, ArmV5Exception exception)
{
	core->idle_candidate = FALSE;
	core->wait.end = 0;
	core->idle_loop = FALSE;
	core->is_halt = FALSE;
	arm_v5_enter(&core->state, exception);
#ifdef ARM926_TRACE
	if (exception == ARM_V5_IRQ || exception == ARM_V5_FIQ) {
		arm926_trace_interrupt(core);
	}
#endif
}

static void check_idle(TargetCoreType *core, uint32 pc, uint32 insn)
{
	/* Neither the control field nor the branch changes the condition flags. */
	if (core->idle_candidate && pc == core->idle_pc + 4U && (insn & 0x0fffffffU) == 0x0afffffdU &&
		!arm926_pending(core)) {
		core->idle_loop = TRUE;
		core->is_halt = TRUE;
	}
	core->idle_candidate = (insn & 0x0ffff000U) == 0x0321f000U && !arm926_user(core);
	if (core->idle_candidate) {
		core->idle_pc = pc;
	}
}

Std_ReturnType arm926_execute(TargetCoreType *core, uint32 insn)
{
	uint32 pc = core->state.r[15];
	uint32 cond = insn >> 28U;
	Std_ReturnType err = STD_E_OK;

	core->fault = NULL;
	core->fault_address = pc;
	core->exception = 0;
	core->next_pc = pc + 4U;
	bool passed = cond >= ARM_COND_AL || ConditionHolds(cond, ArmAPSR(core));

	if (passed) {
		err = find_executor(core, pc, insn)(core, insn);
	}
	if (err == STD_E_OK) {
		core->state.r[15] = core->next_pc;
		if (core->spin_enabled) {
			check_idle(core, pc, passed ? insn : 0);
			/* A recent load only selects candidates. Verify the next iteration. */
			if (core->wait.end || (core->next_pc != pc + 4U && core->next_pc < pc &&
				pc - core->next_pc < 32U && core->wait.last_load - core->next_pc < pc - core->next_pc)) {
				arm926_wait_step(core, pc, passed ? insn : 0);
			}
		}
	}
	if (err == STD_E_INVALID) {
		return STD_E_DECODE;
	}
	return err;
}

Std_ReturnType arm926_step(TargetCoreType *core)
{
	uint32 pc = core->state.r[15];
	uint32 insn;
	Std_ReturnType err;

	if (core->fiq && !(core->state.cpsr & ARM_MASK_FIQ)) {
		enter(core, ARM_V5_FIQ);
		return STD_E_OK;
	}
	if (core->irq && !(core->state.cpsr & ARM_MASK_IRQ)) {
		enter(core, ARM_V5_IRQ);
		return STD_E_OK;
	}
	if (core->is_halt) {
		if (core->idle_loop || (!core->irq && !core->fiq)) {
			return STD_E_OK;
		}
		core->is_halt = FALSE;
		core->idle_loop = FALSE;
	}
	if (core->state.cpsr & ARM_THUMB) {
		core->fault = "Thumb execution is unavailable";
		return STD_E_EXEC;
	}
	err = arm926_access(core, pc, 4U, &insn, ARM_V5_EXECUTE, arm926_user(core));
	if (err != STD_E_OK) {
		enter(core, ARM_V5_PREFETCH_ABORT);
		return STD_E_OK;
	}
	err = arm926_execute(core, insn);
	if (err == STD_E_DECODE) {
		enter(core, ARM_V5_UNDEFINED);
		return STD_E_OK;
	}
	if (err != STD_E_OK && core->exception) {
		enter(core, core->exception);
		return STD_E_OK;
	}
	if (err != STD_E_OK) {
		fprintf(stderr, "ARM926: %s at 0x%08x (pc=0x%08x insn=0x%08x)\n",
			core->fault, core->fault_address, pc, insn);
	}
	return err;
}

/* A skip may end at either half of the loop. Restore the next instruction
 * before checking the interrupt so its LR is the same as without a skip. */
Std_ReturnType arm926_clock(TargetCoreType *core, uint64 clock)
{
	if (core->idle_loop) {
		core->state.r[15] = core->idle_pc + (uint32)((clock - core->idle_clock) & 1U) * 4U;
		return arm926_step(core);
	}
	Std_ReturnType err = arm926_step(core);

	if (core->idle_loop) {
		core->idle_clock = clock + 1U;
	}
	return err;
}
