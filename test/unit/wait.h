static CpuType cpu;

Std_ReturnType arm926_supply(CpuType *machine, CoreIdType id, uint64 clock)
{
	CpuCoreType *current = &machine->cores[id];
	Std_ReturnType err = arm926_clock(&current->core, clock);

	if (err == STD_E_OK) {
		current->elaps++;
	}
	return err;
}

static TargetCoreType *start_wait(bool skip, uint32 address)
{
	TargetCoreType *target = &cpu.cores[0].core;

	arm926_reset(target);
	cpu.cores[0].elaps = 0;
	target->spin_enabled = skip;
	target->state.cpsr = ARM_SVC;
	target->state.r[15] = 0x100;
	target->state.r[1] = address;
	target->state.r[2] = 1;
	put(0x100, 0xe5910000);	/* LDR r0, [r1] */
	put(0x104, 0xe3500000);	/* CMP r0, #0 */
	put(0x108, 0x0afffffc);	/* BEQ 0x100 */
	put(0x200, 0);
	device_value = reads = 0;
	return target;
}

static void batch(uint64 limit, uint64 expected)
{
	uint64 clock = cpu.cores[0].elaps;
	uint64 executed;

	CHECK(cpu_supply_clocks_for(&cpu, 0, limit, &clock, &executed) == STD_E_OK);
	CHECK(executed == expected && clock == cpu.cores[0].elaps);
}

static void interrupt_wait(uint32 event)
{
	ArmV5State reference;

	for (uint32 skip = 0; skip <= 1; skip++) {
		TargetCoreType *target = start_wait(skip, 0x200);
		put(0x18, 0xe5812000);	/* STR r2, [r1] */
		put(0x1c, 0xe25ef004);	/* SUBS pc, lr, #4 */
		batch(event, event);
		CHECK(target->state.r[15] == 0x100 + 4 * (event % 3));
		arm926_set_interrupt(target, FALSE, TRUE);
		batch(1, 1);
		CHECK(target->state.r[15] == 0x18);
		CHECK(target->state.r[14] == 0x104 + 4 * (event % 3));
		arm926_set_interrupt(target, FALSE, FALSE);
		batch(2, 2);
		CHECK(get(0x200) == 1);
		uint32 remaining = event % 3 ? 6 - event % 3 : 3;
		batch(remaining, remaining);
		CHECK(target->state.r[15] == 0x10c && target->state.r[0] == 1);
		if (skip) {
			CHECK(!memcmp(&target->state, &reference, sizeof(reference)));
		}
		else {
			reference = target->state;
		}
	}
}

static void wait_loops(void)
{
	for (uint32 event = 29; event <= 31; event++) {
		interrupt_wait(event);
	}
	TargetCoreType *target = start_wait(TRUE, 0x10000);
	stable = TRUE;
	batch(0, 0);
	batch(2, 2);
	CHECK(reads == 1 && target->state.r[15] == 0x108);
	batch(28, 28);
	CHECK(reads == 3 && target->state.r[15] == 0x100);
	device_value = 1;
	stable = FALSE;
	batch(30, 1);
	CHECK(reads == 4 && target->state.r[0] == 1);
	batch(2, 2);
	CHECK(target->state.r[15] == 0x10c);

	target = start_wait(TRUE, 0x10000);
	stable = TRUE;
	target->state.r[3] = 0x200;
	device_value = 7;
	put(0x104, 0xe5830000);	/* STR r0, [r3] */
	put(0x108, 0xeafffffc);	/* B 0x100 */
	batch(30, 30);
	CHECK(reads == 10 && get(0x200) == 7);

	target = start_wait(TRUE, 0x10000);
	stable = TRUE;
	put(0x104, 0xe2822001);	/* ADD r2, r2, #1 */
	put(0x108, 0xeafffffc);
	batch(30, 30);
	CHECK(target->state.r[2] == 11 && reads == 10);
	put(0x104, 0xe10f3000);	/* MRS r3, CPSR */
	batch(30, 30);
	CHECK(reads == 20);
	arm926_clear_cache(target);
}
