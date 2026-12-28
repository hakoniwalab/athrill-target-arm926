#include "cpu.h"
#include "bus.h"
#include "std_cpu_ops.h"
#include "arm_exec.h"
#include "concrete_executor/target/dbg_target_cpu.h"
#include <stdlib.h>

ATHRILL_CPU_DEFINITION

Std_ReturnType arm926_read(uint32 address, uint32 size, uint32 *value)
{
	uint8 byte = 0;
	uint16 half = 0;
	Std_ReturnType err;

	if (size == 4U) {
		return bus_get_data32(0, address, value);
	}
	if (size == 2U) {
		err = bus_get_data16(0, address, &half);
		*value = half;
		return err;
	}
	err = bus_get_data8(0, address, &byte);
	*value = byte;
	return err;
}

Std_ReturnType arm926_write(uint32 address, uint32 size, uint32 value)
{
	if (size == 4U) {
		return bus_put_data32(0, address, value);
	}
	if (size == 2U) {
		return bus_put_data16(0, address, (uint16)value);
	}
	return bus_put_data8(0, address, (uint8)value);
}

static void release_cache(void)
{
	arm926_clear_cache(&virtual_cpu.cores[0].core);
}

void cpu_init(void)
{
	if (cpu_config_get_core_id_num() != 1) {
		fprintf(stderr, "ARM926 requires one core (-c1)\n");
		exit(1);
	}
	atexit(release_cache);
	cpu_reset(0);
}

void cpu_reset(CoreIdType id)
{
	arm926_reset(&virtual_cpu.cores[id].core);
}

Std_ReturnType cpu_supply_clock(CoreIdType id)
{
	CpuCoreType *cpu = &virtual_cpu.cores[id];
	if (cpu->core.is_halt) {
		cpu->elaps++;
		return STD_E_OK;
	}
	Std_ReturnType err = arm926_step(&cpu->core);

	if (err == STD_E_OK) {
		cpu->elaps++;
	}
	return err;
}

Std_ReturnType cpu_supply_clocks(CoreIdType id, uint64 max_clocks, uint64 *clock, uint64 *executed)
{
	TargetCoreType *core = &virtual_cpu.cores[id].core;
	Std_ReturnType err = STD_E_OK;

	*executed = 0;
	while (*executed < max_clocks) {
		(*clock)++;
		(*executed)++;
		err = cpu_supply_clock(id);
		if (err != STD_E_OK || core->is_halt || core->device_accessed) {
			break;
		}
	}
	core->device_accessed = FALSE;
	return err;
}

void cpu_set_current_core(CoreIdType id)
{
	virtual_cpu.current_core = &virtual_cpu.cores[id];
}

std_bool cpu_is_halt(CoreIdType id)
{
	return virtual_cpu.cores[id].core.is_halt;
}

std_bool cpu_is_halt_all(void)
{
	return cpu_is_halt(0);
}

void cpu_mpu_construct_containers(CoreIdType id)
{
	(void)id;
}

void cpu_illegal_opcode_trap(CoreIdType id)
{
	(void)id;
}

std_bool cpu_illegal_access(CoreIdType id)
{
	(void)id;
	return FALSE;
}

uint32 cpu_get_current_core_id(void)
{
	return 0;
}

uint32 cpu_get_ep(const TargetCoreType *core)
{
	(void)core;
	return 0;
}

uint32 cpu_get_current_core_register(uint32 i)
{
	return i < 16U ? virtual_cpu.current_core->core.r[i] : 0U;
}

AthrillAddrType cpu_get_current_core_pc(void)
{
	return cpu_get_pc(&virtual_cpu.current_core->core);
}

void cpu_set_core_pc(CoreIdType id, AthrillAddrType pc)
{
	virtual_cpu.cores[id].core.r[15] = pc;
}

uint32 cpu_get_current_core_sp(void)
{
	return cpu_get_sp(&virtual_cpu.current_core->core);
}

uint32 cpu_get_current_core_ep(void)
{
	return 0;
}

AthrillAddrType cpu_get_return_addr(const TargetCoreType *core)
{
	return core->r[14];
}

CoreIdType cpu_get_core_id(const TargetCoreType *core)
{
	return core->core_id;
}

void dbg_target_print_cpu(uint32 id)
{
	const TargetCoreType *core = &virtual_cpu.cores[id].core;

	printf("ARM926 CPSR 0x%08x\n", core->cpsr);
	for (uint32 i = 0; i < 16U; i++) {
		printf("r%-2u 0x%08x%c", i, core->r[i], i % 4U == 3U ? '\n' : ' ');
	}
}

void cpu_debug_print_mpu_status(uint32 id)
{
	(void)id;
}
