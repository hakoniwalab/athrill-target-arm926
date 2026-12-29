#include "arm_exec.h"
#include "arm_wait.h"
#include "std_errno.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static TargetCoreType core;
static uint8 memory[65536];
static uint32 reads;
static uint32 device_value;
static bool stable;

static void check(bool passed, const char *expression, int line)
{
	if (!passed) {
		fprintf(stderr, "line %d: %s\n", line, expression);
		exit(1);
	}
}

#define CHECK(expression) check((expression), #expression, __LINE__)

Std_ReturnType arm926_read(TargetCoreType *cpu, uint32 address, uint32 size, uint32 *value)
{
	if (address == 0x10000) {
		reads++;
		*value = device_value;
		if (!stable) {
			cpu->device_accessed = TRUE;
		}
		return STD_E_OK;
	}
	if (address == 0xdead0000) {
		arm926_set_interrupt(cpu, FALSE, TRUE);
		arm926_set_interrupt(cpu, TRUE, TRUE);
	}
	if (address > sizeof(memory) - size) {
		return STD_E_SEGV;
	}
	*value = 0;
	memcpy(value, &memory[address], size);
	return STD_E_OK;
}

Std_ReturnType arm926_write(TargetCoreType *cpu, uint32 address, uint32 size, uint32 value)
{
	(void)cpu;
	if (address > sizeof(memory) - size) {
		return STD_E_SEGV;
	}
	memcpy(&memory[address], &value, size);
	return STD_E_OK;
}

uint8 *arm926_window(TargetCoreType *cpu, uint32 physical, uint32 size, bool write)
{
	(void)cpu;
	(void)write;
	return physical <= sizeof(memory) - size ? &memory[physical] : NULL;
}

static void put(uint32 address, uint32 value)
{
	CHECK(arm926_write(&core, address, 4, value) == STD_E_OK);
}

static uint32 get(uint32 address)
{
	uint32 value;
	CHECK(arm926_read(&core, address, 4, &value) == STD_E_OK);
	return value;
}

static Std_ReturnType run(uint32 word)
{
	core.state.r[15] = 0x100;
	put(core.state.r[15], word);
	return arm926_execute(&core, get(core.state.r[15]));
}

static void alignment(void)
{
	static const uint32 words[] = { 0x44332211, 0x11443322, 0x22114433, 0x33221144 };

	arm926_reset(&core);
	for (uint32 offset = 0; offset < 4; offset++) {
		put(0x200, words[0]);
		core.state.r[1] = 0x200 + offset;
		CHECK(run(0xe5910000) == STD_E_OK);	/* LDR */
		CHECK(core.state.r[0] == words[offset]);
		CHECK(run(0xe5810000) == STD_E_OK);	/* STR */
		CHECK(get(0x200) == words[offset]);
	}
	put(0x200, 0x4499aabb);
	core.state.r[1] = 0x201;
	CHECK(run(0xe1d100b0) == STD_E_OK);	/* LDRH */
	CHECK(core.state.r[0] == 0xaabb);
	CHECK(run(0xe1d100f0) == STD_E_OK);	/* LDRSH */
	CHECK(core.state.r[0] == 0xffffaabb);
	core.state.r[0] = 0x9876;
	CHECK(run(0xe1c100b0) == STD_E_OK);	/* STRH */
	CHECK(get(0x200) == 0x44999876);

	for (uint32 offset = 1; offset <= 3; offset++) {
		core.state.r[2] = 0x200 + offset;
		put(0x200, 0x12345678);
		put(0x204, 0xabcdef01);
		CHECK(run(0xe1c200d0) == STD_E_OK);	/* LDRD */
		CHECK(core.state.r[0] == 0x12345678 && core.state.r[1] == 0xabcdef01);
		core.state.r[0] = 0xaabbccdd;
		CHECK(run(0xe1c200f0) == STD_E_OK);	/* STRD */
		CHECK(get(0x200) == 0xaabbccdd && get(0x204) == 0xabcdef01);
		CHECK(run(0xe8b20003) == STD_E_OK);	/* LDMIA r2!, {r0,r1} */
		CHECK(core.state.r[0] == 0xaabbccdd && core.state.r[1] == 0xabcdef01);
		CHECK(core.state.r[2] == 0x208 + offset);
		CHECK(run(0xe8a20003) == STD_E_OK);	/* STMIA r2!, {r0,r1} */
		CHECK(get(0x208) == 0xaabbccdd && get(0x20c) == 0xabcdef01);
		CHECK(core.state.r[2] == 0x210 + offset);
	}
	core.state.sctlr = SCTLR_ALIGNMENT;
	core.state.r[1] = 0x201;
	core.state.r[2] = 0x203;
	CHECK(run(0xe5910000) == STD_E_SEGV && core.fault_address == 0x201);
	CHECK(core.state.data_status == 1 && core.state.far == 0x201);
	CHECK(run(0xe1c100b0) == STD_E_SEGV && core.fault_address == 0x201);
	CHECK(run(0xe8b20003) == STD_E_SEGV && core.state.r[2] == 0x203);
	CHECK(run(0xe1c200f0) == STD_E_SEGV && get(0x200) == 0xaabbccdd);
}

static void swap(void)
{
	arm926_reset(&core);
	core.state.r[1] = 0x201;
	core.state.r[2] = 0xabcd9876;
	put(0x200, 0x44332211);
	CHECK(run(0xe1010092) == STD_E_OK);	/* SWP */
	CHECK(core.state.r[0] == 0x11443322 && get(0x200) == 0xabcd9876);
	CHECK(run(0xe1410092) == STD_E_OK);	/* SWPB */
	CHECK(core.state.r[0] == 0x98 && get(0x200) == 0xabcd7676);
	CHECK(run(0xe1012092) == STD_E_OK);	/* source is also destination */
	CHECK(core.state.r[2] == 0x76abcd76 && get(0x200) == 0xabcd9876);
	CHECK(run(0x01010092) == STD_E_OK);	/* EQ fails */
	CHECK(get(0x200) == 0xabcd9876);
}

static void program_counter(void)
{
	arm926_reset(&core);
	core.state.r[1] = 0x200;
	CHECK(run(0xe1a0000f) == STD_E_OK && core.state.r[0] == 0x108);
	CHECK(run(0xe581f000) == STD_E_OK && get(0x200) == 0x10c);
	CHECK(run(0xe8818001) == STD_E_OK && get(0x204) == 0x10c);
	core.state.r[0] = 0x303;
	CHECK(run(0xe1a0f000) == STD_E_OK && core.state.r[15] == 0x300);
	CHECK(!(core.state.cpsr & ARM_THUMB));
	core.state.r[0] = 0x302;
	CHECK(run(0xe12fff20) == STD_E_OK && core.state.r[15] == 0x300);	/* BXJ */
	CHECK(run(0xe12fff30) == STD_E_OK && core.state.r[14] == 0x104);	/* BLX */
	put(0x200, 0x302);
	CHECK(run(0xe591f000) == STD_E_OK && core.state.r[15] == 0x300);
	put(0x204, 0x401);
	CHECK(run(0xe8b18001) == STD_E_EXEC && core.fault_address == 0x400);
	CHECK(core.state.r[1] == 0x208 && (core.state.cpsr & ARM_THUMB));
	arm926_reset(&core);
	core.state.r[0] = 0x303;
	CHECK(run(0xe12fff10) == STD_E_EXEC && core.fault_address == 0x302);
	arm926_reset(&core);
	CHECK(run(0xfb000000) == STD_E_EXEC && core.fault_address == 0x10a);
	CHECK(core.state.r[14] == 0x104 && (core.state.cpsr & ARM_THUMB));
	arm926_reset(&core);
	core.state.r[1] = 0x200;
	put(0x200, 0x501);
	CHECK(run(0xe591f000) == STD_E_EXEC && core.fault_address == 0x500);
	arm926_reset(&core);
	core.state.r[0] = 0x401;
	CHECK(run(0xe12fff30) == STD_E_EXEC && core.fault_address == 0x400);
	CHECK(core.state.r[14] == 0x104);
	arm926_reset(&core);
	core.state.r[14] = 0x403;
	core.state.spsr[BANK_SVC] = ARM_USR | ARM_THUMB;
	CHECK(run(0xe1b0f00e) == STD_E_EXEC && core.fault_address == 0x402);
	CHECK(core.state.cpsr == (ARM_USR | ARM_THUMB));
}

static void modes(void)
{
	static const uint32 modes[] = { ARM_USR, ARM_SVC, ARM_ABT, ARM_UND, ARM_IRQ, ARM_FIQ };

	arm926_reset(&core);
	for (uint32 i = 0; i < BANK_COUNT; i++) {
		CHECK(arm926_change_mode(&core, modes[i]) == STD_E_OK);
		core.state.r[13] = 0x1000 + i;
		core.state.r[14] = 0x2000 + i;
		if (i != 0) {
			core.state.r[0] = 0x800000d3 + i;
			CHECK(run(0xe16ff000) == STD_E_OK);	/* MSR SPSR_fsxc, r0 */
		}
		if (i == 0 || modes[i] == ARM_FIQ) {
			for (uint32 reg = 8; reg <= 12; reg++) {
				core.state.r[reg] = i * 100 + reg;
			}
		}
	}
	for (uint32 i = 0; i < BANK_COUNT; i++) {
		CHECK(arm926_change_mode(&core, modes[i]) == STD_E_OK);
		CHECK(core.state.r[13] == 0x1000 + i && core.state.r[14] == 0x2000 + i);
		if (i != 0) {
			CHECK(run(0xe14f0000) == STD_E_OK && core.state.r[0] == 0x800000d3 + i);
		}
		for (uint32 reg = 8; reg <= 12; reg++) {
			CHECK(core.state.r[reg] == (modes[i] == ARM_FIQ ? 500 : 0) + reg);
		}
	}
	CHECK(arm926_change_mode(&core, ARM_SYS) == STD_E_OK);
	CHECK(core.state.r[13] == 0x1000 && core.state.r[14] == 0x2000);
	CHECK(arm926_change_mode(&core, 0) == STD_E_INVALID);
	CHECK(arm926_change_mode(&core, ARM_SVC) == STD_E_OK);
	core.state.r[1] = 0x200;
	CHECK(run(0xe8c16000) == STD_E_OK);	/* STMIA r1, {sp,lr}^ */
	CHECK(get(0x200) == 0x1000 && get(0x204) == 0x2000);
	put(0x200, 0x4000);
	put(0x204, 0x8000);
	CHECK(run(0xe8d16000) == STD_E_OK);	/* LDMIA r1, {sp,lr}^ */
	CHECK(core.state.r[13] == 0x1001 && core.state.r[14] == 0x2001);
	core.state.r[0] = 0xa80000d0;
	CHECK(run(0xe16ff000) == STD_E_OK);
	core.state.r[14] = 0x307;
	CHECK(run(0xe25ef004) == STD_E_OK);	/* SUBS pc, lr, #4 */
	CHECK(core.state.cpsr == 0xa80000d0 && core.state.r[15] == 0x300);
	CHECK(core.state.r[13] == 0x4000 && core.state.r[14] == 0x8000);
	core.state.r[0] = 0xd3;
	CHECK(run(0xe121f000) == STD_E_OK && core.state.cpsr == 0xa80000d0);
	CHECK(arm926_change_mode(&core, ARM_SVC) == STD_E_OK);
	core.state.r[1] = 0x200;
	put(0x204, 0x501);
	CHECK(run(0xe8f18001) == STD_E_OK && core.state.r[15] == 0x500);
	CHECK(core.state.cpsr == 0xa80000d0 && core.state.r[1] == 0x208);
}

static void decoder(void)
{
	static const uint32 newer[] = {
		0xe6bf0f31, 0xe6af0071, 0xe6510f92, 0xe6a70011, 0xe6810012,	/* v6 media */
		0xe1910f9f, 0xe1820f91, 0xe1d10f9f, 0xf57ff01f,	/* exclusives */
		0xf10c0080, 0xf1010200, 0xf96d0513, 0xf8b00a00,	/* CPS, SETEND, SRS, RFE */
		0xe3010234, 0xe3450678, 0xe7e70251, 0xe7cb0211, 0xe6ff0f31, 0xe0603291,	/* v6T2 */
		0xf57ff05f, 0xf57ff04f, 0xf57ff06f, 0xf4d0f000, 0xf590f000, 0xe730f211,	/* v7 */
		0xe1010042, 0xe1910c9f, 0xe1000200, 0xe1200200,	/* CRC, LDA, banked status */
		0xee300a81, 0xed910b00, 0xeef10a10, 0xf2020844, 0xf420070f,	/* VFP and NEON */
		0xfc410100, 0xfc510100, 0xffffffff, 0xf1a00000, 0xf5810000, 0xf7f000f0
	};
	arm926_reset(&core);
	for (uint32 i = 0; i < sizeof(newer) / sizeof(newer[0]); i++) {
		CHECK(arm_decode32(newer[i]) == ARM_UNDEFINED);
	}
	CHECK(arm_decode32(0xee010f10) == ARM_MCR);
	CHECK(arm_decode32(0xee110f10) == ARM_MRC);
	CHECK(arm_decode32(0xec410100) == ARM_MCRR);
	CHECK(arm_decode32(0xec510100) == ARM_MRRC);
	CHECK(arm_decode32(0xee010102) == ARM_CDP);
	CHECK(arm_decode32(0xed900100) == ARM_LDC);
	CHECK(arm_decode32(0xed800100) == ARM_STC);
	CHECK(arm_decode32(0xfe110110) == ARM_MRC2);
	CHECK(arm926_change_mode(&core, ARM_USR) == STD_E_OK);
	CHECK(run(0xee010f10) == STD_E_DECODE);
	CHECK(arm926_change_mode(&core, ARM_SVC) == STD_E_OK);
	CHECK(run(0xe7f000f0) == STD_E_DECODE && core.fault_address == 0x100);
	CHECK(run(0xf57ff05f) == STD_E_DECODE);
	CHECK(run(0x03010234) == STD_E_OK);	/* EQ fails */
	CHECK(run(0xe1212374) == STD_E_EXEC && core.fault_address == 0x1234);
	CHECK(run(0xef654321) == STD_E_EXEC && core.fault_address == 0x654321);
	CHECK(run(0xf5d1f000) == STD_E_OK);
	for (uint32 hint = 0; hint < 4096; hint++) {
		CHECK(arm_decode32(0xe320f000 | hint) == ARM_MSR_i_A1_AS);
		CHECK(run(0xe320f000 | hint) == STD_E_OK && core.state.cpsr == 0xd3);
	}
}

static void unpredictable(void)
{
	arm926_reset(&core);
	core.state.r[1] = 0x200;
	CHECK(run(0xe1011092) == STD_E_DECODE);	/* SWP base is destination */
	CHECK(run(0xe1c210d0) == STD_E_DECODE);	/* odd LDRD destination */
	CHECK(run(0xe8b10003) == STD_E_DECODE);	/* LDM writes back a loaded base */
	CHECK(run(0xe8a10003) == STD_E_DECODE);	/* STM base is not first */
	CHECK(run(0xe0000390) == STD_E_DECODE);	/* MUL destination is first source */
	CHECK(run(0xe120f000) == STD_E_DECODE);	/* MSR register with empty mask */
	CHECK(run(0xe1a0f110) == STD_E_DECODE);	/* register shift to PC */
	CHECK(run(0xe1c2e0d0) == STD_E_DECODE);	/* LDRD pair includes PC */
	CHECK(run(0xe8b10000) == STD_E_DECODE);	/* empty register list */
}

static void cache(void)
{
	arm926_reset(&core);
	CHECK(run(0xe3a00001) == STD_E_OK && core.state.r[0] == 1);
	CHECK(run(0xe2800002) == STD_E_OK && core.state.r[0] == 3);
	CHECK(run(0xe2800002) == STD_E_OK && core.state.r[0] == 5);
	core.state.r[15] = 0x1100;
	put(0x1100, 0xe3a00007);
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[0] == 7);
	CHECK(run(0xe2800002) == STD_E_OK && core.state.r[0] == 9);
	arm926_clear_cache(&core);
}

#include "system.h"
#include "wait.h"
#include "snapshot.h"

int main(void)
{
	exceptions();
	interrupt_sources();
	coprocessor();
	idle();
	fault_status();
	domains();
	tlb();
	alignment();
	swap();
	program_counter();
	modes();
	decoder();
	unpredictable();
	cache();
	wait_loops();
	snapshot();
	return 0;
}
