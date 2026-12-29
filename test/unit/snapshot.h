#include "arm_state.h"

MpuAddressRegionOperationType default_memory_operation;

typedef struct {
	uint8 bytes[16384];
	uint32 offset;
	uint32 size;
	AthrillStateMode mode;
	bool refused;
	struct {
		uint32 offset;
		uint32 width;
		uint64 invalid;
	} bad[1024];
	uint32 bad_count;
} CpuFile;

static void reject_value(void *context, const char *reason)
{
	(void)reason;
	((CpuFile *)context)->refused = TRUE;
}

static uint64_t cpu_value(void *context, const char *name, AthrillStateType type, void *field, uint64_t most)
{
	CpuFile *file = context;
	bool save = file->mode == ATHRILL_STATE_SAVE;
	uint32 width = type == ATHRILL_STATE_TYPE_U64 ? 8 : type == ATHRILL_STATE_TYPE_U32 ? 4 : 1;
	uint32 length = type == ATHRILL_STATE_TYPE_BOOL ? sizeof(int) : width;
	uint64 bits = 0;
	CHECK(file->offset + width <= sizeof(file->bytes));
	if (save) {
		memcpy(&bits, field, length);
		bool mode = !strcmp(name, "cpsr") && file->offset == 64;
		bool aligned = !strcmp(name, "ttbr") || !strcmp(name, "mask") || !strcmp(name, "page");
		uint64 maximum = width == 8 ? UINT64_MAX : width == 4 ? UINT32_MAX : UINT8_MAX;
		if (mode || aligned || most < maximum) {
			uint32 i = file->bad_count++;
			CHECK(i < sizeof(file->bad) / sizeof(file->bad[0]));
			file->bad[i].offset = file->offset;
			file->bad[i].width = width;
			file->bad[i].invalid = mode ? 0 : aligned ? 1 : most + 1;
		}
		for (uint32 i = 0; i < width; i++) {
			file->bytes[file->offset + i] = bits >> (8U * i);
		}
	}
	else {
		if (file->offset + width > file->size) {
			file->refused = TRUE;
			return 0;
		}
		for (uint32 i = 0; i < width; i++) {
			bits |= (uint64)file->bytes[file->offset + i] << (8U * i);
		}
	}
	file->offset += width;
	if (bits > most) {
		file->refused = TRUE;
		return 0;
	}
	if (file->mode == ATHRILL_STATE_LOAD && field) {
		memcpy(field, &bits, length);
	}
	return bits;
}

static uint32 random_word(void)
{
	static uint32 seed = 5371;
	seed = seed * 1664525U + 1013904223U;
	return seed;
}

static void random_core(void)
{
	arm926_reset(&core);
	ArmV5State *s = &core.state;
	for (uint32 i = 0; i < 16; i++) {
		s->r[i] = random_word();
		core.wait.registers[i] = random_word();
	}
	for (uint32 i = 0; i < BANK_COUNT; i++) {
		s->stack_link[i][0] = random_word();
		s->stack_link[i][1] = random_word();
		s->spsr[i] = (random_word() & ARM_FLAGS) | ARM_SVC;
	}
	for (uint32 i = 0; i < 5; i++) {
		s->user_high[i] = random_word();
		s->fiq_high[i] = random_word();
	}
	for (uint32 i = 0; i < 2; i++) {
		s->cache_lockdown[i] = random_word();
		s->tlb_lockdown[i] = random_word();
	}
	s->cpsr = (random_word() & ARM_FLAGS) | ARM_SVC | ARM_MASK_IRQ | ARM_MASK_FIQ;
	s->sctlr = SCTLR_RESET | SCTLR_MMU;
	s->ttbr = 0x4000;
	s->dacr = (random_word() & ~3U) | 1U;
	s->data_status = random_word() & 255U;
	s->instruction_status = random_word() & 255U;
	s->far = random_word();
	core.irq = TRUE;
	core.spin_enabled = TRUE;
	core.idle_pc = random_word();
	core.idle_clock = ((uint64)random_word() << 32) | random_word();
	core.wait.next = random_word();
	core.wait.cpsr = ARM_SVC;
	core.wait.repeat = 4U;
	core.warning_count = core.warning_capacity = 3U;
	core.warnings = malloc(core.warning_count * sizeof(uint32));
	CHECK(core.warnings != NULL);
	for (uint32 i = 0; i < core.warning_count; i++) {
		core.warnings[i] = random_word();
	}

	put(0x5000, 0x8003);
	put(0x8000, 0x1033);
	put(0x8004, 0x2003);
	put(0x1000, 0xe3a02001);
	put(0x2000, 0xe3a02002);
	uint32 word;
	CHECK(arm926_access(&core, 0x40000000, 4, &word, ARM_V5_READ, FALSE) == STD_E_OK);
	CHECK(arm926_access(&core, 0x40000400, 4, &word, ARM_V5_READ, FALSE) == STD_E_SEGV);
	core.state.r[15] = 0x40000000;
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[2] == 1);
	core.state.r[15] = 0x40000000;
	put(0x8000, 0x2033);
	put(0x8004, 0x2033);
}

static void snapshot(void)
{
	static CpuFile file, again;
	static uint8 restored_memory[sizeof(memory)];
	static TargetCoreType copy;
	static MpuAddressMapType map;
	Arm926TlbBindings bindings = {0};
	MpuAddressRegionType ram = {
		.type = GLOBAL_MEMORY, .size = sizeof(memory), .mask = MPU_ADDRESS_REGION_MASK_ALL,
		.data = memory, .ops = &default_memory_operation,
	};
	map.dynamic_map_num = 1;
	map.dynamic_map = &ram;
	map.read_hint = 1;
	map.write_hint = 0;
	AthrillStateIo io = { .context = &file, .mode = ATHRILL_STATE_SAVE, .value = cpu_value, .refuse = reject_value };
	random_core();
	file.mode = io.mode;
	arm926_core_state(&core, &map, &bindings, &io);
	CHECK(!file.refused && file.offset > 0);
	file.size = file.offset;
	arm926_reset(&copy);
	memcpy(restored_memory, memory, sizeof(memory));
	ram.data = restored_memory;
	TargetCoreType empty = copy;
	io.mode = file.mode = ATHRILL_STATE_CHECK;
	file.offset = 0;
	arm926_core_state(&copy, &map, &bindings, &io);
	CHECK(!file.refused && file.offset == file.size && !memcmp(&copy, &empty, sizeof(copy)));
	for (uint32 i = 0; i < file.bad_count; i++) {
		uint32 pos = file.bad[i].offset;
		uint32 width = file.bad[i].width;
		uint8 saved[8];
		memcpy(saved, &file.bytes[pos], width);
		for (uint32 j = 0; j < width; j++) {
			file.bytes[pos + j] = file.bad[i].invalid >> (8U * j);
		}
		file.refused = FALSE;
		file.offset = 0;
		arm926_core_state(&copy, &map, &bindings, &io);
		CHECK(file.refused && !memcmp(&copy, &empty, sizeof(copy)));
		memcpy(&file.bytes[pos], saved, width);
	}
	io.mode = file.mode = ATHRILL_STATE_LOAD;
	file.refused = FALSE;
	file.offset = 0;
	arm926_core_state(&copy, &map, &bindings, &io);
	arm926_bind_tlbs(&copy, &map, &bindings, NULL);
	CHECK(!file.refused && file.offset == file.size);
	CHECK(map.read_hint == 1 && map.write_hint == 0);
	io.mode = again.mode = ATHRILL_STATE_SAVE;
	io.context = &again;
	arm926_core_state(&copy, &map, &bindings, &io);
	CHECK(!again.refused && again.offset == file.size && !memcmp(again.bytes, file.bytes, file.size));
	/* Nothing may be forgotten: both have only 32-bit members. */
	CHECK(!memcmp(&copy.state, &core.state, sizeof(core.state)) && !memcmp(&copy.wait, &core.wait, sizeof(core.wait)));
	CHECK(copy.irq && (copy.state.cpsr & ARM_MASK_IRQ));
	CHECK(copy.instruction_tlb[0].host == &restored_memory[0x1000]);
	CHECK(copy.data_tlb[0].host == &restored_memory[0x1000]);
	CHECK(arm926_step(&copy) == STD_E_OK && copy.state.r[2] == 1);
	uint32 word;
	CHECK(arm926_access(&copy, 0x40000000, 4, &word, ARM_V5_READ, FALSE) == STD_E_OK && word == 0xe3a02001);
	CHECK(arm926_access(&copy, 0x40000400, 4, &word, ARM_V5_READ, FALSE) == STD_E_SEGV);
	arm926_clear_cache(&core);
	arm926_clear_cache(&copy);
}
