#ifndef ATHRILL_ARM926_TARGET_CPU_H
#define ATHRILL_ARM926_TARGET_CPU_H

#include "arm_common/arm_v5_mmu.h"

#define ATHRILL_TARGET_ARCH "ARM926EJ-S (ARMv5TE)"
#define ATHRILL_TARGET_VERSION "0.1.0"

typedef enum {
	CpuMemoryAccess_NONE, CpuMemoryAccess_READ, CpuMemoryAccess_WRITE, CpuMemoryAccess_EXEC
} CpuMemoryAccessType;

typedef enum { OpCodeId_Illegal, OpCodeId_Num } OpCodeId;
typedef struct { uint32 instruction; } OpDecodedCodeType;

#define ARM926_TLB_SLOTS 256U
#define ARM926_TLB_MASK 0x3ffU
#define ARM926_INVALID_TAG 0xffffffffU

typedef struct {
	uint32 tags[2][3];
	uint8 *host;
	uint32 page;
	ArmV5Translation translation;
} Arm926TlbEntry;

#define ARM926_PAGE_SIZE 4096U
#define ARM926_CACHE_SLOTS 256U

struct DecodePage;

typedef struct {
	uint32 last_load;
	uint32 end;
	uint32 next;
	uint32 registers[16];
	uint32 cpsr;
	uint32 repeat;
} Arm926Wait;

/* C++ files of the core use this structure too: in C, bool is an int here. */
typedef struct TargetCoreTypeTag {
	CoreIdType core_id;
	ArmV5State state;
	Arm926TlbEntry instruction_tlb[ARM926_TLB_SLOTS];
	Arm926TlbEntry data_tlb[ARM926_TLB_SLOTS];
	uint32 *warnings;
	uint32 warning_count;
	uint32 warning_capacity;
	uint32 idle_pc;
	uint64 idle_clock;
	std_bool idle_candidate;
	std_bool idle_loop;
	std_bool spin_enabled;
	std_bool irq;
	std_bool fiq;
	ArmV5Exception exception;
	uint32 next_pc;
	struct DecodePage *pages[ARM926_CACHE_SLOTS];
	const char *fault;
	uint32 fault_address;
	std_bool is_halt;
	std_bool device_accessed;
	std_bool stable_read;
	Arm926Wait wait;
} TargetCoreType;

static inline AthrillAddrType cpu_get_pc(const TargetCoreType *core)
{
	return core->state.r[15];
}

static inline uint32 cpu_get_sp(const TargetCoreType *core)
{
	return core->state.r[13];
}

#endif
