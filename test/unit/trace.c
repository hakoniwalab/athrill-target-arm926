#include "cpu.h"
#include "cpuemu_ops.h"
#include "trace.h"
#include <stdio.h>

void arm926_trace_init(void)
{
	virtual_cpu.target_state.device.trace = (Arm926Trace){ .hash = 14695981039346656037ULL };
}

void arm926_trace_skip(uint64 skipped)
{
	virtual_cpu.target_state.device.trace.wait_clocks += skipped;
}

static void record(uint64 value)
{
	Arm926Trace *trace = &virtual_cpu.target_state.device.trace;

	for (unsigned i = 0; i < 8; i++) {
		trace->hash = (trace->hash ^ (value & 255U)) * 1099511628211ULL;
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
	virtual_cpu.target_state.device.trace.writes++;
}

void arm926_trace_interrupt(const TargetCoreType *core)
{
	uint32 link = core->state.r[14];

	event(link - 4U, core->state.r[15], link, 0);
	virtual_cpu.target_state.device.trace.interrupts++;
}

void arm926_trace_finish(void)
{
	const Arm926Trace *trace = &virtual_cpu.target_state.device.trace;

	fprintf(stderr, "TRACE %016llx writes=%llu interrupts=%llu clocks=%llu elapsed=%llu wait=%llu\n",
		(unsigned long long)trace->hash, (unsigned long long)trace->writes, (unsigned long long)trace->interrupts,
		(unsigned long long)cpuemu_get_clock(), (unsigned long long)virtual_cpu.cores[0].elaps,
		(unsigned long long)trace->wait_clocks);
}
