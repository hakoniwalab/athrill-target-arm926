#include "cpu.h"
#include "cpuemu_ops.h"
#include "trace.h"
#include <stdio.h>

static uint64 hash = 14695981039346656037ULL;
static uint64 writes;
static uint64 interrupts;
static uint64 wait_clocks;

void arm926_trace_skip(uint64 skipped)
{
	wait_clocks += skipped;
}

static void record(uint64 value)
{
	for (unsigned i = 0; i < 8; i++) {
		hash = (hash ^ (value & 255U)) * 1099511628211ULL;
		value >>= 8;
	}
}

static void event(uint32 pc, uint32 address, uint32 value, uint32 size)
{
	record(cpuemu_get_clock());
	record(pc);
	record(address);
	record(value);
	record(size);
}

void arm926_trace_write(uint32 address, uint32 size, uint32 value)
{
	event(virtual_cpu.cores[0].core.state.r[15], address, value, size);
	writes++;
}

void arm926_trace_interrupt(const TargetCoreType *core)
{
	uint32 link = core->state.r[14];

	event(link - 4U, core->state.r[15], link, 0);
	interrupts++;
}

void arm926_trace_finish(void)
{
	fprintf(stderr, "TRACE %016llx writes=%llu interrupts=%llu clocks=%llu elapsed=%llu wait=%llu\n",
		(unsigned long long)hash, (unsigned long long)writes, (unsigned long long)interrupts,
		(unsigned long long)cpuemu_get_clock(), (unsigned long long)virtual_cpu.cores[0].elaps,
		(unsigned long long)wait_clocks);
}
