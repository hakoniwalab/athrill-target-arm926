#include "cpu.h"
#include "bus.h"
#include "cpuemu_ops.h"
#include "mpu_ops.h"
#include "mpu.h"
#include "std_cpu_ops.h"
#include "arm_exec.h"
#include "concrete_executor/target/dbg_target_cpu.h"
#include <stdlib.h>

ATHRILL_CPU_DEFINITION

uint8 *arm926_window(TargetCoreType *core, uint32 physical, uint32 size, bool write)
{
	AthrillAddrType start;
	AthrillAddrType length;
	uint8 *data;
	std_bool writable;
	MpuAddressRegionEnumType type = mpu_address_region_type_get(physical, NULL);

	if (type != GLOBAL_MEMORY && type != READONLY_MEMORY) {
		return NULL;
	}
	if (mpu_get_memory_window(core->core_id, physical, &start, &length, &data, &writable) != STD_E_OK ||
		(write && !writable) || size > length - (physical - start)) {
		return NULL;
	}
	return data + (physical - start);
}

static bool device_address(uint32 address, uint32 size)
{
	for (uint32 i = 0; i < MPU_CONFIG_REGION_NUM; i++) {
		const MpuAddressRegionType *region = &mpu_address_map.map[i];

		if (region->type == DEVICE && region->size >= size && address - region->start <= region->size - size) {
			return TRUE;
		}
	}
	return FALSE;
}

Std_ReturnType arm926_read(TargetCoreType *core, uint32 address, uint32 size, uint32 *value)
{
	uint8 byte = 0;
	uint16 half = 0;
	Std_ReturnType err;

	if (!device_address(address, size)) {
		return STD_E_SEGV;
	}
	core->device_accessed = TRUE;
	if (size == 4U) {
		return bus_get_data32(core->core_id, address, value);
	}
	if (size == 2U) {
		err = bus_get_data16(core->core_id, address, &half);
		*value = half;
		return err;
	}
	err = bus_get_data8(core->core_id, address, &byte);
	*value = byte;
	return err;
}

Std_ReturnType arm926_write(TargetCoreType *core, uint32 address, uint32 size, uint32 value)
{
	if (!device_address(address, size)) {
		return STD_E_SEGV;
	}
	core->device_accessed = TRUE;
	if (size == 4U) {
		return bus_put_data32(core->core_id, address, value);
	}
	if (size == 2U) {
		return bus_put_data16(core->core_id, address, (uint16)value);
	}
	return bus_put_data8(core->core_id, address, (uint8)value);
}

static std_bool halt_ready(CoreIdType id)
{
	return !arm926_pending(&virtual_cpu.cores[id].core);
}

static std_bool branch_to_self(CoreIdType id, AthrillAddrType pc)
{
	TargetCoreType *core = &virtual_cpu.cores[id].core;
	uint32 word;

	return arm926_access(core, pc, 4U, &word, ARM_V5_EXECUTE,
		(core->state.cpsr & ARM_MODE_MASK) == ARM_USR) == STD_E_OK && word == 0xeafffffeU;
}

static const AthrillIdleSpinHaltTargetOps halt_ops = {
	.name = "ARM926",
	.halt_ready = halt_ready,
	.is_branch_to_self = branch_to_self,
};

void cpu_init(void)
{
	if (cpu_config_get_core_id_num() != 1) {
		fprintf(stderr, "ARM926 requires one core (-c1)\n");
		exit(1);
	}
	athrill_idle_spin_halt_register_target(&halt_ops);
	cpu_reset(0);
}

static uint32 boot_parameter(const char *name)
{
	uint32 value = 0;

	if (cpuemu_get_devcfg_value(name, &value) != STD_E_OK) {
		(void)cpuemu_get_devcfg_value_hex(name, &value);
	}
	return value;
}

void cpu_reset(CoreIdType id)
{
	TargetCoreType *core = &virtual_cpu.cores[id].core;
	uint32 skip = 0;

	arm926_reset(core);
	core->state.r[1] = boot_parameter("DEVICE_CONFIG_ARM926_MACHINE_NUMBER");
	core->state.r[2] = boot_parameter("DEVICE_CONFIG_ARM926_PARAMETERS_ADDRESS");
	(void)cpuemu_get_devcfg_value("DEBUG_FUNC_ENABLE_SKIP_CLOCK", &skip);
	core->spin_enabled = skip == 1U;
}

static Std_ReturnType supply(CpuType *cpu, CoreIdType id, uint64 clock)
{
	CpuCoreType *current = &cpu->cores[id];
	TargetCoreType *core = &current->core;
	uint32 pc = core->state.r[15];

	if (pc == cpu->halt.idle_pc && athrill_idle_spin_halt_before_execute(id)) {
		current->elaps++;
		return STD_E_OK;
	}
	Std_ReturnType err = arm926_clock(core, clock);

	if (err == STD_E_OK) {
		current->elaps++;
		if (cpu->halt.spin_halt && pc == core->state.r[15]) {
			athrill_idle_spin_halt_after_execute(id, pc);
		}
	}
	return err;
}

Std_ReturnType cpu_supply_clock_for(CpuType *cpu, CoreIdType id)
{
	return supply(cpu, id, cpuemu_get_clock());
}

Std_ReturnType cpu_supply_clock(CoreIdType id)
{
	return cpu_supply_clock_for(&virtual_cpu, id);
}

Std_ReturnType cpu_supply_clocks_for(CpuType *cpu, CoreIdType id, uint64 max_clocks, uint64 *clock, uint64 *executed)
{
	TargetCoreType *core = &cpu->cores[id].core;
	Std_ReturnType err = STD_E_OK;

	*executed = 0;
	while (*executed < max_clocks && !core->is_halt && !core->device_accessed) {
		(*clock)++;
		(*executed)++;
		err = supply(cpu, id, *clock);
		if (err != STD_E_OK) {
			break;
		}
	}
	core->device_accessed = FALSE;
	return err;
}

Std_ReturnType cpu_supply_clocks(CoreIdType id, uint64 max_clocks, uint64 *clock, uint64 *executed)
{
	return cpu_supply_clocks_for(&virtual_cpu, id, max_clocks, clock, executed);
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
	return i < 16U ? virtual_cpu.current_core->core.state.r[i] : 0U;
}

AthrillAddrType cpu_get_current_core_pc(void)
{
	return cpu_get_pc(&virtual_cpu.current_core->core);
}

void cpu_set_core_pc(CoreIdType id, AthrillAddrType pc)
{
	virtual_cpu.cores[id].core.state.r[15] = pc;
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
	return core->state.r[14];
}

CoreIdType cpu_get_core_id(const TargetCoreType *core)
{
	return core->core_id;
}

void dbg_target_print_cpu(uint32 id)
{
	const TargetCoreType *core = &virtual_cpu.cores[id].core;

	printf("ARM926 CPSR 0x%08x\n", core->state.cpsr);
	for (uint32 i = 0; i < 16U; i++) {
		printf("r%-2u 0x%08x%c", i, core->state.r[i], i % 4U == 3U ? '\n' : ' ');
	}
}

void cpu_debug_print_mpu_status(uint32 id)
{
	(void)id;
}
