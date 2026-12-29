#include "arm_state.h"
#include "arm_exec.h"
#include <stdlib.h>
#include <string.h>

static uint32 registers(ArmV5State *state, const AthrillStateIo *io)
{
	for (uint32 i = 0; i < 16; i++) {
		ATHRILL_STATE_U32(io, state, r[i], UINT32_MAX);
	}
	uint32 cpsr = ATHRILL_STATE_U32(io, state, cpsr, UINT32_MAX);
	if (arm_v5_bank(cpsr & ARM_MODE_MASK) == BANK_COUNT) {
		io->refuse(io->context, "invalid CPU mode");
	}
	for (uint32 i = 0; i < BANK_COUNT; i++) {
		ATHRILL_STATE_U32(io, state, stack_link[i][0], UINT32_MAX);
		ATHRILL_STATE_U32(io, state, stack_link[i][1], UINT32_MAX);
		ATHRILL_STATE_U32(io, state, spsr[i], UINT32_MAX);
	}
	for (uint32 i = 0; i < 5; i++) {
		ATHRILL_STATE_U32(io, state, user_high[i], UINT32_MAX);
		ATHRILL_STATE_U32(io, state, fiq_high[i], UINT32_MAX);
	}
	uint32 sctlr = ATHRILL_STATE_U32(io, state, sctlr, SCTLR_RESET | SCTLR_WRITABLE);
	if ((sctlr & ~SCTLR_WRITABLE) != SCTLR_RESET) {
		io->refuse(io->context, "invalid SCTLR");
	}
	if (ATHRILL_STATE_U32(io, state, ttbr, UINT32_MAX) & 0x3fffU) {
		io->refuse(io->context, "unaligned TTBR");
	}
	ATHRILL_STATE_U32(io, state, dacr, UINT32_MAX);
	ATHRILL_STATE_U32(io, state, data_status, 255U);
	ATHRILL_STATE_U32(io, state, instruction_status, 255U);
	ATHRILL_STATE_U32(io, state, far, UINT32_MAX);
	for (uint32 i = 0; i < 2; i++) {
		ATHRILL_STATE_U32(io, state, cache_lockdown[i], UINT32_MAX);
		ATHRILL_STATE_U32(io, state, tlb_lockdown[i], UINT32_MAX);
	}
	ATHRILL_STATE_U32(io, state, pid, 0U);
	return sctlr;
}

static const MpuAddressRegionType *region(const MpuAddressMapType *map, uint32 index)
{
	return index < map->dynamic_map_num ? &map->dynamic_map[index] : &map->map[index - map->dynamic_map_num];
}

static bool covers(const MpuAddressRegionType *r, uint32 physical, uint8 tags)
{
	return (r->type == GLOBAL_MEMORY || (r->type == READONLY_MEMORY && !(tags & 0x12U))) &&
		r->ops == &default_memory_operation && r->mask == MPU_ADDRESS_REGION_MASK_ALL &&
		r->size >= ARM926_TLB_MASK + 1U && physical >= r->start &&
		physical - r->start <= r->size - (ARM926_TLB_MASK + 1U);
}

static uint32 backing(const MpuAddressMapType *map, const Arm926TlbEntry *entry, uint8 tags)
{
	uint32 physical = entry->translation.physical;
	uint32 count = map->dynamic_map_num + MPU_CONFIG_REGION_NUM;
	for (uint32 i = 0; i < count; i++) {
		const MpuAddressRegionType *r = region(map, i);
		if (covers(r, physical, tags) && r->data && r->data + (physical - r->start) == entry->host) {
			return i;
		}
	}
	return count;
}

static void tlb(Arm926TlbEntry *entries, const MpuAddressMapType *map, uint32 *bindings, uint32 sctlr,
	const AthrillStateIo *io)
{
	const bool load = io->mode == ATHRILL_STATE_LOAD;
	const bool writing = io->mode == ATHRILL_STATE_SAVE || io->mode == ATHRILL_STATE_ASK;
	const ArmV5State state = { .sctlr = sctlr };
	uint32 count = map->dynamic_map_num + MPU_CONFIG_REGION_NUM;
	for (uint32 i = 0; i < ARM926_TLB_SLOTS; i++) {
		Arm926TlbEntry *entry = &entries[i];
		uint32 page = ATHRILL_STATE_U32(io, entry, page, UINT32_MAX);
		if (load) {
			entry->host = NULL;
			memset(entry->tags, 0xff, sizeof(entry->tags));
		}
		if (page == ARM926_INVALID_TAG) {
			continue;
		}
		ArmV5Translation *t = &entry->translation;
		uint32 physical = ATHRILL_STATE_U32(io, t, physical, UINT32_MAX);
		uint32 mask = ATHRILL_STATE_U32(io, t, mask, 0xfffffU);
		ATHRILL_STATE_U32(io, t, domain, 15U);
		uint32 ap = ATHRILL_STATE_U32(io, t, permissions, 3U);
		if ((page & ARM926_TLB_MASK) || (page >> 10U) % ARM926_TLB_SLOTS != i ||
			(mask != 0x3ffU && mask != 0xfffU && mask != 0xffffU && mask != 0xfffffU) ||
			((page ^ physical) & mask)) {
			io->refuse(io->context, "invalid TLB translation");
		}
		uint8 tags = 0;
		if (writing) {
			for (uint32 j = 0; j < 6; j++) {
				if (entry->tags[j / 3][j % 3] == page) {
					tags |= 1U << j;
				}
			}
		}
		tags = io->value(io->context, "tags", ATHRILL_STATE_TYPE_U8, &tags, 0x3fU);
		if (!tags) {
			continue;
		}
		uint32 index = writing ? backing(map, entry, tags) : 0;
		index = io->value(io->context, "region", ATHRILL_STATE_TYPE_U32, &index, count - 1U);
		const MpuAddressRegionType *r = region(map, index);
		if (!covers(r, physical, tags) || (!r->data && !r->is_malloc)) {
			io->refuse(io->context, "invalid TLB backing");
		}
		for (uint32 user = 0; user < 2; user++) {
			uint32 bits = (tags >> (3 * user)) & 7U;
			bool read = arm_v5_permitted(&state, ap, user, FALSE);
			bool write = arm_v5_permitted(&state, ap, user, TRUE) && r->type == GLOBAL_MEMORY;
			if (bits != ((read ? 5U : 0U) | (write ? 2U : 0U))) {
				io->refuse(io->context, "invalid TLB tags");
			}
			if (load) {
				for (uint32 access = 0; access < 3; access++) {
					if (bits & (1U << access)) {
						entry->tags[user][access] = page;
					}
				}
			}
		}
		if (load) {
			bindings[i] = index;
		}
	}
}

static void warnings(TargetCoreType *core, const AthrillStateIo *io)
{
	uint32 count = ATHRILL_STATE_U32(io, core, warning_count, 1048576U);
	if (io->mode == ATHRILL_STATE_LOAD && count) {
		core->warnings = malloc(count * sizeof(*core->warnings));
		if (!core->warnings) {
			core->warning_count = 0;
			io->refuse(io->context, "cannot allocate warning list");
			return;
		}
		core->warning_capacity = count;
	}
	for (uint32 i = 0; i < count; i++) {
		uint32 *field = io->mode == ATHRILL_STATE_CHECK ? NULL : &core->warnings[i];
		io->value(io->context, "warning", ATHRILL_STATE_TYPE_U32, field, UINT32_MAX);
	}
}

void arm926_core_state(TargetCoreType *core, const MpuAddressMapType *map, Arm926TlbBindings *bindings,
	const AthrillStateIo *io)
{
	if (io->mode == ATHRILL_STATE_LOAD) {
		arm926_clear_cache(core);
	}
	uint32 sctlr = registers(&core->state, io);
	ATHRILL_STATE_BOOL(io, core, irq);
	ATHRILL_STATE_BOOL(io, core, fiq);
	ATHRILL_STATE_BOOL(io, core, is_halt);
	ATHRILL_STATE_BOOL(io, core, idle_candidate);
	ATHRILL_STATE_BOOL(io, core, idle_loop);
	ATHRILL_STATE_BOOL(io, core, spin_enabled);
	ATHRILL_STATE_BOOL(io, core, device_accessed);
	ATHRILL_STATE_U32(io, core, idle_pc, UINT32_MAX);
	ATHRILL_STATE_U64(io, core, idle_clock);
	Arm926Wait *wait = &core->wait;
	ATHRILL_STATE_U32(io, wait, last_load, UINT32_MAX);
	ATHRILL_STATE_U32(io, wait, end, UINT32_MAX);
	ATHRILL_STATE_U32(io, wait, next, UINT32_MAX);
	for (uint32 i = 0; i < 16; i++) {
		ATHRILL_STATE_U32(io, wait, registers[i], UINT32_MAX);
	}
	ATHRILL_STATE_U32(io, wait, cpsr, UINT32_MAX);
	ATHRILL_STATE_U32(io, wait, repeat, 8U);
	tlb(core->instruction_tlb, map, bindings->region[0], sctlr, io);
	tlb(core->data_tlb, map, bindings->region[1], sctlr, io);
	warnings(core, io);
}

void arm926_bind_tlbs(TargetCoreType *core, const MpuAddressMapType *map, const Arm926TlbBindings *bindings,
	const AthrillStateParts *parts)
{
	for (uint32 table = 0; table < 2; table++) {
		Arm926TlbEntry *entries = table ? core->data_tlb : core->instruction_tlb;
		for (uint32 i = 0; i < ARM926_TLB_SLOTS; i++) {
			Arm926TlbEntry *entry = &entries[i];
			if (entry->tags[0][ARM_V5_READ] == ARM926_INVALID_TAG &&
				entry->tags[1][ARM_V5_READ] == ARM926_INVALID_TAG) {
				continue;
			}
			const MpuAddressRegionType *r = region(map, bindings->region[table][i]);
			if (!r->data) {
				parts->refuse(parts->context, "cpu", "", "missing TLB backing");
				continue;
			}
			entry->host = r->data + (entry->translation.physical - r->start);
		}
	}
}
