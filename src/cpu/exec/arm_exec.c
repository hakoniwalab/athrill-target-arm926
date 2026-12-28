#include "arm_exec.h"
#include "arm_common/arm_pseudo_multiple.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
	for (uint32 i = 0; i < ARM926_CACHE_SLOTS; i++) {
		free(core->pages[i]);
		core->pages[i] = NULL;
	}
}

void arm926_reset(TargetCoreType *core)
{
	arm926_clear_cache(core);
	memset(core, 0, sizeof(*core));
	core->cpsr = ARM_SVC | 0xc0U;
}

static uint32 bank(uint32 mode)
{
	switch (mode) {
	case ARM_USR:
	case ARM_SYS:
		return BANK_USER;
	case ARM_FIQ:
		return BANK_FIQ;
	case ARM_IRQ:
		return BANK_IRQ;
	case ARM_SVC:
		return BANK_SVC;
	case ARM_ABT:
		return BANK_ABT;
	case ARM_UND:
		return BANK_UND;
	default:
		return BANK_COUNT;
	}
}

Std_ReturnType arm926_change_mode(TargetCoreType *core, uint32 mode)
{
	uint32 old = bank(core->cpsr & ARM_MODE_MASK);
	uint32 next = bank(mode);

	if (old == BANK_COUNT || next == BANK_COUNT) {
		return STD_E_INVALID;
	}
	if (old != next) {
		memcpy(core->stack_link[old], &core->r[13], sizeof(core->stack_link[old]));
		memcpy(&core->r[13], core->stack_link[next], sizeof(core->stack_link[next]));
		if (old == BANK_FIQ || next == BANK_FIQ) {
			uint32 *save = old == BANK_FIQ ? core->fiq_high : core->user_high;
			uint32 *load = old == BANK_FIQ ? core->user_high : core->fiq_high;

			memcpy(save, &core->r[8], sizeof(core->fiq_high));
			memcpy(&core->r[8], load, sizeof(core->fiq_high));
		}
	}
	core->cpsr = (core->cpsr & ~ARM_MODE_MASK) | mode;
	return STD_E_OK;
}

Std_ReturnType arm926_mrs(TargetCoreType *core, uint32 rd, bool saved)
{
	uint32 current = bank(core->cpsr & ARM_MODE_MASK);

	if (saved && current == BANK_USER) {
		return STD_E_INVALID;
	}
	core->r[rd] = saved ? core->spsr[current] : core->cpsr;
	return STD_E_OK;
}

static Std_ReturnType write_cpsr(TargetCoreType *core, uint32 value)
{
	Std_ReturnType err = arm926_change_mode(core, value & ARM_MODE_MASK);

	if (err == STD_E_OK) {
		core->cpsr = value;
	}
	return err;
}

Std_ReturnType arm926_msr(TargetCoreType *core, bool saved, uint32 mask, uint32 value)
{
	uint32 mode = core->cpsr & ARM_MODE_MASK;
	uint32 current = bank(mode);
	uint32 fields = (mask & 8U) ? ARM_FLAGS : 0U;

	if (!mask) {
		return STD_E_OK;
	}
	if ((mask & 1U) && mode != ARM_USR) {
		fields |= saved ? 0xffU : (0xffU & ~ARM_THUMB);
	}
	if (saved) {
		if (current == BANK_USER) {
			return STD_E_INVALID;
		}
		core->spsr[current] = (core->spsr[current] & ~fields) | (value & fields);
		return STD_E_OK;
	}
	return write_cpsr(core, (core->cpsr & ~fields) | (value & fields));
}

Std_ReturnType ArmExceptionReturn(TargetCoreType *core, uint32 address)
{
	uint32 current = bank(core->cpsr & ARM_MODE_MASK);

	if (current == BANK_USER || write_cpsr(core, core->spsr[current]) != STD_E_OK) {
		return STD_E_INVALID;
	}
	if (core->cpsr & ARM_THUMB) {
		return ArmBXWritePC(core, address | 1U);
	}
	return ArmBranchWritePC(core, address);
}

/* The base comes from the current mode even when the list uses User registers. */
static Std_ReturnType user_transfer(TargetCoreType *core, const arm_ls_multiple_input_type *in,
	bool load, bool up, bool before, arm_ls_output_type *out)
{
	uint32 mode = core->cpsr & ARM_MODE_MASK;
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
	if (bank(core->cpsr & ARM_MODE_MASK) == BANK_USER) {
		return STD_E_INVALID;
	}
	/* LDM with PC and ^ uses the SPSR for the state, not bit zero of PC. */
	in.exception_return = TRUE;
	return ArmMultipleTransfer(core, &in, TRUE, up, before, &out);
}

Std_ReturnType arm926_svc(TargetCoreType *core, uint32 insn)
{
	core->fault = "SVC";
	core->fault_address = insn & 0xffffffU;
	return STD_E_EXEC;
}

Std_ReturnType arm926_bkpt(TargetCoreType *core, uint32 insn)
{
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
	(void)core;
	(void)insn;
	return STD_E_DECODE;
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

Std_ReturnType arm926_step(TargetCoreType *core)
{
	uint32 pc = core->r[15];
	uint32 insn = 0;
	Std_ReturnType err;

	core->fault = NULL;
	core->fault_address = pc;
	core->next_pc = pc + 4U;
	if (core->cpsr & ARM_THUMB) {
		core->fault = "Thumb execution is unavailable";
		err = STD_E_EXEC;
	}
	else {
		err = arm926_read(pc, 4U, &insn);
	}
	if (err == STD_E_OK) {
		uint32 cond = insn >> 28U;
		if (cond >= ARM_COND_AL || ConditionHolds(cond, ArmAPSR(core))) {
			err = find_executor(core, pc, insn)(core, insn);
		}
	}
	if (err == STD_E_OK) {
		core->r[15] = core->next_pc;
		return STD_E_OK;
	}
	if (err == STD_E_INVALID) {
		err = STD_E_DECODE;
	}
	if (core->fault == NULL) {
		core->fault = err == STD_E_DECODE ? "Undefined instruction" : "Bus fault";
	}
	fprintf(stderr, "ARM926: %s at 0x%08x (pc=0x%08x insn=0x%08x)\n",
		core->fault, core->fault_address, pc, insn);
	return err;
}
