#ifndef ATHRILL_ARM926_EXEC_H
#define ATHRILL_ARM926_EXEC_H

#include "target_cpu.h"
#include "arm_decode.h"

typedef Std_ReturnType (*AArch32Executor)(TargetCoreType *core, uint32 insn);
extern const AArch32Executor arm_executors[ARM_ID_NUM];

void arm926_reset(TargetCoreType *core);
void arm926_clear_cache(TargetCoreType *core);
Std_ReturnType arm926_step(TargetCoreType *core);
Std_ReturnType arm926_change_mode(TargetCoreType *core, uint32 mode);
Std_ReturnType arm926_mrs(TargetCoreType *core, uint32 rd, bool saved);
Std_ReturnType arm926_msr(TargetCoreType *core, bool saved, uint32 mask, uint32 value);
Std_ReturnType arm926_multiple(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_svc(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_bkpt(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_udf(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_coprocessor(TargetCoreType *core, uint32 insn);
Std_ReturnType arm926_read(uint32 address, uint32 size, uint32 *value);
Std_ReturnType arm926_write(uint32 address, uint32 size, uint32 value);

#endif
