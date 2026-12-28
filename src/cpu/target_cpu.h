#ifndef ATHRILL_ARM926_TARGET_CPU_H
#define ATHRILL_ARM926_TARGET_CPU_H

#include "std_types.h"

#define ATHRILL_TARGET_ARCH "ARM926EJ-S (ARMv5TE)"
#define ATHRILL_TARGET_VERSION "0.1.0"

typedef enum {
	CpuMemoryAccess_NONE, CpuMemoryAccess_READ, CpuMemoryAccess_WRITE, CpuMemoryAccess_EXEC
} CpuMemoryAccessType;

typedef enum { OpCodeId_Illegal, OpCodeId_Num } OpCodeId;
typedef struct { uint32 instruction; } OpDecodedCodeType;

enum {
	ARM_USR = 0x10, ARM_FIQ = 0x11, ARM_IRQ = 0x12, ARM_SVC = 0x13,
	ARM_ABT = 0x17, ARM_UND = 0x1b, ARM_SYS = 0x1f
};

enum {
	BANK_USER, BANK_FIQ, BANK_IRQ, BANK_SVC, BANK_ABT, BANK_UND, BANK_COUNT
};

#define ARM_MODE_MASK 0x1fU
#define ARM_THUMB 0x20U
#define ARM_FLAGS 0xf8000000U
#define SCTLR_ALIGNMENT 2U
#define ARM926_PAGE_SIZE 4096U
#define ARM926_CACHE_SLOTS 256U

struct DecodePage;

typedef struct TargetCoreTypeTag {
	CoreIdType core_id;
	uint32 r[16];
	uint32 cpsr;
	uint32 stack_link[BANK_COUNT][2];
	uint32 user_high[5];
	uint32 fiq_high[5];
	uint32 spsr[BANK_COUNT];
	uint32 sctlr;
	uint32 next_pc;
	struct DecodePage *pages[ARM926_CACHE_SLOTS];
	const char *fault;
	uint32 fault_address;
	bool is_halt;
	bool device_accessed;
} TargetCoreType;

static inline AthrillAddrType cpu_get_pc(const TargetCoreType *core)
{
	return core->r[15];
}

static inline uint32 cpu_get_sp(const TargetCoreType *core)
{
	return core->r[13];
}

#endif
