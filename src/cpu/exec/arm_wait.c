#include "arm_exec.h"
#include "arm_wait.h"
#ifdef ARM926_TRACE
#include "trace.h"
#endif
#include <string.h>

static bool load(ArmId id)
{
	return (id >= ARM_LDRD_r_A1_off && id <= ARM_LDRD_r_A1_pre) ||
		(id >= ARM_LDRH_r_A1_off && id <= ARM_LDRD_i_A1_pre) ||
		(id >= ARM_LDRH_i_A1_off && id <= ARM_LDRSH_i_A1_pre) ||
		(id >= ARM_LDR_l_A1 && id <= ARM_LDRB_l_A1) ||
		(id >= ARM_LDR_i_A1_off && id <= ARM_LDR_i_A1_pre) ||
		(id >= ARM_LDRB_i_A1_off && id <= ARM_LDRB_i_A1_pre) ||
		(id >= ARM_LDR_r_A1_off && id <= ARM_LDR_r_A1_pre) ||
		(id >= ARM_LDRB_r_A1_off && id <= ARM_LDRB_r_A1_pre) ||
		id == ARM_LDRT_A1 || id == ARM_LDRT_A2 || id == ARM_LDRBT_A1 || id == ARM_LDRBT_A2;
}

static bool safe_instruction(uint32 insn)
{
	if (!insn) {
		return TRUE;
	}
	ArmId id = arm_decode32(insn);
	if (load(id)) {
		return TRUE;
	}
	/* Ordinary data processing can change flags, but cannot restore an SPSR. */
	return id >= ARM_AND_r_A1_RRX && id <= ARM_MVNS_i_A1 && id != ARM_MSR_i_A1_AS &&
		((insn >> 12U) & 15U) != 15U;
}

void arm926_wait_step(TargetCoreType *core, uint32 pc, uint32 insn)
{
	Arm926Wait *wait = &core->wait;
	const ArmV5State *state = &core->state;
	uint32 next = state->r[15];

	if (core->device_accessed || core->is_halt) {
		wait->end = 0;
		return;
	}
	if (wait->end && pc < wait->end && pc == wait->next && next == pc + 4U &&
		safe_instruction(insn)) {
		wait->next = next;
		return;
	}
	if (next >= pc || pc - next >= 32U || (insn & 0x0f000000U) != 0x0a000000U ||
		wait->last_load - next >= pc - next) {
		wait->end = 0;
		return;
	}
	/* Only a complete straight-line iteration inside this batch is evidence.
	 * A device event, exception or other control transfer breaks the proof. */
	if (wait->end == pc && wait->next == pc && wait->registers[15] == next &&
		wait->cpsr == state->cpsr && !memcmp(wait->registers, state->r, sizeof(state->r))) {
		wait->repeat = (pc - next) / 4U + 1U;
	}
	wait->end = pc;
	wait->last_load = UINT32_MAX;
	wait->next = next;
	wait->cpsr = state->cpsr;
	memcpy(wait->registers, state->r, sizeof(state->r));
}

static uint64 skip_iterations(TargetCoreType *core, uint64 remaining)
{
	uint32 length = core->wait.repeat;

	core->wait.repeat = 0;
	if (core->device_accessed || core->is_halt || arm926_pending(core)) {
		return 0;
	}
	return remaining - remaining % length;
}

Std_ReturnType cpu_supply_clocks_for(CpuType *cpu, CoreIdType id, uint64 max_clocks, uint64 *clock, uint64 *executed)
{
	TargetCoreType *core = &cpu->cores[id].core;
	Std_ReturnType err = STD_E_OK;

	*executed = 0;
	core->wait.last_load = UINT32_MAX;
	core->wait.end = 0;
	core->wait.repeat = 0;
	while (*executed < max_clocks && !core->is_halt && !core->device_accessed) {
		(*clock)++;
		(*executed)++;
		err = arm926_supply(cpu, id, *clock);
		if (err != STD_E_OK) {
			break;
		}
		if (core->wait.repeat) {
			uint64 skipped = skip_iterations(core, max_clocks - *executed);

			*clock += skipped;
			*executed += skipped;
			cpu->cores[id].elaps += skipped;
#ifdef ARM926_TRACE
			arm926_trace_skip(skipped);
#endif
		}
	}
	core->wait.end = 0;
	core->device_accessed = FALSE;
	return err;
}
