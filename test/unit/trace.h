#ifndef ATHRILL_ARM926_TRACE_H
#define ATHRILL_ARM926_TRACE_H

void arm926_trace_init(void);
void arm926_trace_interrupt(const TargetCoreType *core);
void arm926_trace_write(uint32 address, uint32 size, uint32 value);
void arm926_trace_finish(void);
void arm926_trace_skip(uint64 skipped);

#endif
