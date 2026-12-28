#include "arm_exec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void invalidate(Arm926TlbEntry *entries, bool by_address, uint32 address)
{
	for (uint32 i = 0; i < ARM926_TLB_SLOTS; i++) {
		Arm926TlbEntry *entry = &entries[i];

		if (!by_address || !((entry->page ^ address) & ~entry->translation.mask)) {
			memset(entry->tags, 0xff, sizeof(entry->tags));
			entry->page = ARM926_INVALID_TAG;
		}
	}
}

void arm926_invalidate(TargetCoreType *core, uint32 selection, bool by_address, uint32 address)
{
	if (selection & 1U) {
		invalidate(core->instruction_tlb, by_address, address);
	}
	if (selection & 2U) {
		invalidate(core->data_tlb, by_address, address);
	}
}

static void warn_external(TargetCoreType *core, uint32 physical)
{
	for (uint32 i = 0; i < core->warning_count; i++) {
		if (core->warnings[i] == physical) {
			return;
		}
	}
	if (core->warning_count == core->warning_capacity) {
		uint32 capacity = core->warning_capacity ? core->warning_capacity * 2U : 16U;
		uint32 *warnings = realloc(core->warnings, capacity * sizeof(*warnings));

		if (warnings == NULL) {
			return;
		}
		core->warnings = warnings;
		core->warning_capacity = capacity;
	}
	core->warnings[core->warning_count++] = physical;
	fprintf(stderr, "ARM926: warning: external abort at physical address 0x%08x\n", physical);
}

static bool read_descriptor(void *context, uint32 physical, uint32 *word)
{
	TargetCoreType *core = context;
	uint8 *host = arm926_window(core, physical, 4U, FALSE);

	if (host != NULL) {
		memcpy(word, host, 4U);
		return TRUE;
	}
	if (arm926_read(core, physical, 4U, word) == STD_E_OK) {
		return TRUE;
	}
	warn_external(core, physical);
	return FALSE;
}

static Std_ReturnType abort_access(TargetCoreType *core, uint32 address, ArmV5Access access, uint32 status)
{
	core->fault_address = address;
	if (access == ARM_V5_EXECUTE) {
		core->state.instruction_status = status;
		core->exception = ARM_V5_PREFETCH_ABORT;
	}
	else {
		core->state.data_status = status;
		core->state.far = address;
		core->exception = ARM_V5_DATA_ABORT;
	}
	return STD_E_SEGV;
}

static void fill(Arm926TlbEntry *entry, const ArmV5State *state, uint8 *host, bool writable)
{
	uint32 page = entry->page;
	entry->host = host;
	for (uint32 user = 0; user < 2U; user++) {
		uint32 ap = entry->translation.permissions;
		uint32 read = arm_v5_permitted(state, ap, user, FALSE) ? page : ARM926_INVALID_TAG;
		uint32 write = writable && arm_v5_permitted(state, ap, user, TRUE) ? page : ARM926_INVALID_TAG;

		entry->tags[user][ARM_V5_READ] = read;
		entry->tags[user][ARM_V5_EXECUTE] = read;
		entry->tags[user][ARM_V5_WRITE] = write;
	}
}

Std_ReturnType arm926_access_miss(TargetCoreType *core, Arm926TlbEntry *entry, uint32 address,
	uint32 size, uint32 *value, ArmV5Access access, bool user)
{
	if ((address & (size - 1U)) && (core->state.sctlr & SCTLR_ALIGNMENT)) {
		return abort_access(core, address, access, 1U);
	}
	uint32 page = address & ~ARM926_TLB_MASK;
	uint32 offset = (address & ARM926_TLB_MASK) & ~(size - 1U);
	bool write = access == ARM_V5_WRITE;
	ArmV5Translation translation;

	if (entry->page == page) {
		translation = entry->translation;
	}
	else {
		uint32 status = arm_v5_walk(&core->state, page, read_descriptor, core, &translation);

		if (status) {
			return abort_access(core, address, access, arm_v5_fault_status(&translation, status));
		}
		/* Even a permission miss must keep this translation until invalidated. */
		entry->page = page;
		entry->translation = translation;
		memset(entry->tags, 0xff, sizeof(entry->tags));
	}
	bool section = translation.mask == 0xfffffU;
	if (!arm_v5_permitted(&core->state, translation.permissions, user, write)) {
		uint32 status = section ? 13U : 15U;

		return abort_access(core, address, access, arm_v5_fault_status(&translation, status));
	}
	uint32 physical = translation.physical + offset;
	uint8 *host = arm926_window(core, translation.physical, ARM926_TLB_MASK + 1U, write);

	if (host != NULL) {
		bool writable = write || arm926_window(core, translation.physical, ARM926_TLB_MASK + 1U, TRUE) != NULL;

		fill(entry, &core->state, host, writable);
		return arm926_transfer(host + offset, size, value, access);
	}
	host = arm926_window(core, physical, size, write);
	if (host != NULL) {
		return arm926_transfer(host, size, value, access);
	}
	Std_ReturnType err = write ? arm926_write(core, physical, size, *value) :
		arm926_read(core, physical, size, value);

	if (err == STD_E_OK) {
		return err;
	}
	warn_external(core, physical);
	return abort_access(core, address, access, arm_v5_fault_status(&translation, section ? 8U : 10U));
}
