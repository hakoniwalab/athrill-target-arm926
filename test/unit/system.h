/* Included by arm926.c to use its memory and instruction fixture. */
static void exceptions(void)
{
	arm926_reset(&core);
	CHECK(core.state.cpsr == 0xd3 && core.state.sctlr == SCTLR_RESET);
	core.state.r[15] = 0x100;
	core.state.r[8] = 0x8888;
	core.state.r[13] = 0x3333;
	core.state.r[14] = 0x4444;
	put(0x100, 0xe321f013);	/* MSR CPSR_c, #SVC */
	put(0x104, 0xef000000);
	arm926_set_interrupt(&core, FALSE, TRUE);
	arm926_set_interrupt(&core, TRUE, TRUE);
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 0x104);
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 0x1c);
	CHECK(core.state.cpsr == 0xd1 && core.state.spsr[BANK_FIQ] == ARM_SVC);
	CHECK(core.state.r[14] == 0x108 && core.state.r[8] == 0);
	core.state.r[8] = 0xf1;
	arm926_set_interrupt(&core, TRUE, FALSE);
	put(0x1c, 0xe25ef004);	/* SUBS pc, lr, #4 */
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 0x104);
	CHECK(core.state.r[8] == 0x8888 && core.state.r[13] == 0x3333 && core.state.r[14] == 0x4444);
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 0x18);
	CHECK(core.state.cpsr == 0x92 && core.state.spsr[BANK_IRQ] == ARM_SVC);
	CHECK(core.state.r[14] == 0x108);
	arm926_set_interrupt(&core, FALSE, FALSE);
	put(0x18, 0xe25ef004);
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 0x104);
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 8);
	CHECK(core.state.spsr[BANK_SVC] == ARM_SVC && core.state.r[14] == 0x108);

	arm926_reset(&core);
	core.state.cpsr = ARM_USR | ARM_MASK_FIQ | ARM_APSR_C;
	core.state.sctlr |= SCTLR_VECTORS;
	core.state.r[15] = 0x80000000;
	arm926_set_interrupt(&core, TRUE, TRUE);
	arm926_set_interrupt(&core, FALSE, TRUE);
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 0xffff0018);
	CHECK(core.state.cpsr == (ARM_IRQ | ARM_MASK_FIQ | ARM_MASK_IRQ | ARM_APSR_C));
	CHECK(core.state.r[14] == 0x80000004 && core.state.instruction_status == 0);

	arm926_reset(&core);
	core.state.cpsr = ARM_SYS;
	core.state.r[15] = 0x100;
	core.state.r[1] = 0xdead0000;
	put(0x100, 0xe4910004);	/* LDR r0, [r1], #4, raises both lines on the bus */
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 0x10);
	CHECK(core.state.r[14] == 0x108 && core.state.r[1] == 0xdead0000);
	CHECK(core.state.far == 0xdead0000 && core.state.data_status == 8);
	CHECK(core.irq && core.fiq && core.state.spsr[BANK_ABT] == ARM_SYS);
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 0x1c);
}

static void coprocessor(void)
{
	arm926_reset(&core);
	CHECK(run(0xee100f10) == STD_E_OK && core.state.r[0] == 0x41069265);
	CHECK(run(0xee100f30) == STD_E_OK && core.state.r[0] == 0x01dd20d2);
	CHECK(run(0xee110f10) == STD_E_OK && core.state.r[0] == SCTLR_RESET);
	core.state.r[0] = 0xffffffff;
	CHECK(run(0xee010f10) == STD_E_OK && core.state.sctlr == (SCTLR_RESET | SCTLR_WRITABLE));
	CHECK(run(0xee020f10) == STD_E_OK && core.state.ttbr == 0xffffc000);
	CHECK(run(0xee050f10) == STD_E_OK && core.state.data_status == 0xff);
	CHECK(run(0xee050f30) == STD_E_OK && core.state.instruction_status == 0xff);
	CHECK(run(0xee060f10) == STD_E_OK && core.state.far == 0xffffffff);
	CHECK(run(0xee090f30) == STD_E_OK && run(0xee190f30) == STD_E_OK);
	CHECK(core.state.r[0] == 0xffffffff);
	CHECK(run(0xee0a0f10) == STD_E_OK && run(0xee1a0f10) == STD_E_OK);
	CHECK(core.state.r[0] == 0xffffffff);
	core.state.cpsr |= ARM_FLAGS;
	CHECK(run(0xee17ff7a) == STD_E_OK && core.state.cpsr == (ARM_APSR_Z | ARM_APSR_Q | 0xd3));
	CHECK(run(0xee17ff7e) == STD_E_OK && core.state.cpsr == (ARM_APSR_Z | ARM_APSR_Q | 0xd3));
	CHECK(run(0xee070f9a) == STD_E_OK);	/* drain write buffer */
	CHECK(run(0xee0d0f10) == STD_E_EXEC && core.state.pid == 0xfe000000);
	CHECK(run(0xee110e10) == STD_E_DECODE);
	CHECK(run(0xfe110f10) == STD_E_DECODE);
	CHECK(run(0xee110f30) == STD_E_DECODE);
	CHECK(run(0xee010f10) == STD_E_OK);
	arm926_reset(&core);
	put(0x100, 0xee070f90);	/* wait for interrupt */
	put(0x104, 0xe3a00002);
	core.state.r[15] = 0x100;
	CHECK(arm926_step(&core) == STD_E_OK && core.is_halt && core.state.r[15] == 0x104);
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 0x104);
	arm926_set_interrupt(&core, FALSE, TRUE);
	CHECK(arm926_step(&core) == STD_E_OK && !core.is_halt && core.state.r[0] == 2);
}

static void idle(void)
{
	for (uint32 event = 3; event < 12; event++) {
		uint32 record[2];

		for (uint32 skip = 0; skip <= 1; skip++) {
			arm926_reset(&core);
			core.spin_enabled = skip;
			core.state.r[15] = 0x100;
			put(0x100, 0xe321f053);	/* MSR CPSR_c, #0x53 */
			put(0x104, 0xeafffffd);
			for (uint32 clock = 0; clock < event; clock++) {
				CHECK(arm926_clock(&core, clock) == STD_E_OK);
				if (core.is_halt) {
					CHECK(skip && clock == 1);
					break;
				}
			}
			CHECK(core.is_halt == (skip != 0));
			if (skip) {
				/* A device tick without an interrupt must preserve the phase. */
				CHECK(arm926_clock(&core, 2) == STD_E_OK && core.is_halt);
			}
			arm926_set_interrupt(&core, FALSE, TRUE);
			CHECK(arm926_clock(&core, event) == STD_E_OK && core.state.r[15] == 0x18);
			record[skip] = core.state.r[14];
			CHECK(core.state.spsr[BANK_IRQ] == 0x53);
		}
		CHECK(record[0] == record[1] && record[0] == 0x104 + (event & 1U) * 4U);
	}
	arm926_reset(&core);
	core.state.r[15] = 0x100;
	put(0x100, 0xe3a00001);
	put(0x104, 0xeafffffd);
	CHECK(arm926_clock(&core, 0) == STD_E_OK && arm926_clock(&core, 1) == STD_E_OK);
	CHECK(!core.is_halt);
	core.spin_enabled = FALSE;
}

static void interrupt_sources(void)
{
	static const uint32 modes[] = { ARM_USR, ARM_SVC, ARM_IRQ, ARM_SYS };

	for (uint32 i = 0; i < 4; i++) {
		for (uint32 high = 0; high < 2; high++) {
			for (uint32 fiq = 0; fiq < 2; fiq++) {
				arm926_reset(&core);
				uint32 cpsr = ARM_APSR_Q | ARM_APSR_V | modes[i];
				uint32 base = high ? 0xffff0000 : 0;
				uint32 bank = fiq ? BANK_FIQ : BANK_IRQ;
				uint32 mode = fiq ? ARM_FIQ : ARM_IRQ;

				core.state.sctlr |= high ? SCTLR_VECTORS : 0;
				CHECK(arm_v5_write_cpsr(&core.state, cpsr) == STD_E_OK);
				core.state.r[8] = 0x1234;
				core.state.r[13] = 0x5678;
				core.state.r[14] = 0x9abc;
				core.state.r[15] = 0x100;
				arm926_set_interrupt(&core, fiq, TRUE);
				CHECK(arm926_step(&core) == STD_E_OK);
				CHECK(core.state.r[15] == base + (fiq ? 28U : 24U));
				CHECK(core.state.r[14] == 0x104 && core.state.spsr[bank] == cpsr);
				CHECK(core.state.cpsr == (ARM_APSR_Q | ARM_APSR_V | mode |
					ARM_MASK_IRQ | (fiq ? ARM_MASK_FIQ : 0)));
				CHECK(core.state.r[8] == (fiq ? 0 : 0x1234));
				CHECK(arm_v5_write_cpsr(&core.state, cpsr) == STD_E_OK);
				CHECK(core.state.r[8] == 0x1234 && core.state.r[13] == 0x5678);
				CHECK(core.state.r[14] == (mode == modes[i] ? 0x104 : 0x9abc));
			}
		}
	}
}

static void fault_status(void)
{
	arm926_reset(&core);
	core.state.sctlr |= SCTLR_MMU;
	core.state.ttbr = 0x4000;
	core.state.dacr = 1U << 6;
	core.state.r[1] = 0x40000000;
	put(0x5000, 0);
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 5);
	put(0x5000, 0x8061);
	put(0x8000, 0);
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 0x37);
	put(0x8000, 0x1033);	/* tiny in a coarse table */
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 0x37);
	put(0x5000, 0x90000061);
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 0x3e);
	put(0x5000, 0x80000c62);
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 0x38);
	put(0x5000, 0x8061);
	put(0x8000, 0x80000ff2);
	CHECK(run(0xee080f17) == STD_E_OK);
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 0x3a);
	CHECK(core.warning_count == 2);
	CHECK(run(0xe5910000) == STD_E_SEGV && core.warning_count == 2);
	core.state.ttbr = 0x80000000;
	CHECK(run(0xee080f17) == STD_E_OK);
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 12);
	core.state.r[15] = 0x40000000;
	core.state.far = 0x1234;
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[15] == 12);
	CHECK(core.state.instruction_status == 12 && core.state.far == 0x1234);
	core.state.sctlr |= SCTLR_ALIGNMENT;
	core.state.r[1]++;
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 1);
	CHECK(core.state.far == 0x40000001);
}

static void domains(void)
{
	arm926_reset(&core);
	core.state.sctlr |= SCTLR_MMU;
	core.state.ttbr = 0x4000;
	core.state.r[1] = 0x40000000;
	for (uint32 domain = 0; domain < 16; domain++) {
		put(0x5000, 0x002 | (domain << 5U));
		for (uint32 access = 0; access < 4; access++) {
			core.state.r[0] = access << (domain * 2U);
			CHECK(run(0xee030f10) == STD_E_OK);
			if (access == 3) {
				CHECK(run(0xe5910000) == STD_E_OK);
				continue;
			}
			CHECK(run(0xe5910000) == STD_E_SEGV);
			uint32 status = access == 1 ? 13U : 9U;

			CHECK(core.state.data_status == ((domain << 4U) | status));
		}
	}
}

static void tlb(void)
{
	arm926_reset(&core);
	core.state.sctlr |= SCTLR_MMU;
	core.state.ttbr = 0x4000;
	core.state.dacr = 1;
	put(0x4000, 0xc02);
	put(0x5000, 0x8001);
	put(0x8000, 0x1e42);	/* AP 0, 1, 2, 3 */
	core.state.r[1] = 0x40000000;
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 15);
	put(0x8000, 0x1ff2);
	CHECK(run(0xe5910000) == STD_E_SEGV);	/* denied translation is still present */
	put(0x8000, 0x1e42);
	core.state.r[1] += 0x400;
	CHECK(run(0xe5910000) == STD_E_OK);
	CHECK(run(0xe4b10004) == STD_E_SEGV && core.state.r[1] == 0x40000400);
	core.state.r[1] += 0x400;
	CHECK(run(0xe4b10004) == STD_E_OK && core.state.r[1] == 0x40000804);
	CHECK(run(0xe4a10004) == STD_E_SEGV);
	core.state.r[1] = 0x40000c00;
	CHECK(run(0xe4a10004) == STD_E_OK);

	put(0x8000, 0x0e41);
	put(0x8010, 0x0e41);
	put(0x8020, 0x0e41);
	put(0x8030, 0x0e41);
	CHECK(run(0xee080f17) == STD_E_OK);
	for (uint32 quarter = 0; quarter < 4; quarter++) {
		core.state.r[1] = 0x40000000 + (quarter << 14U);
		CHECK(run(0xe5910000) == (quarter == 0 ? STD_E_SEGV : STD_E_OK));
		CHECK(run(0xe4a10004) == (quarter == 3 ? STD_E_OK : STD_E_SEGV));
	}
	put(0x5000, 0x8003);
	put(0x8000, 0x1033);
	put(0x1000, 0xe3a02001);
	put(0x2000, 0xe3a02002);
	core.state.r[1] = 0x40000000;
	CHECK(run(0xee080f17) == STD_E_OK);	/* invalidate both */
	CHECK(run(0xe5910000) == STD_E_OK && core.state.r[0] == 0xe3a02001);
	core.state.r[15] = 0x40000000;
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[2] == 1);
	put(0x8000, 0x2033);
	CHECK(run(0xe5910000) == STD_E_OK && core.state.r[0] == 0xe3a02001);
	core.state.r[0] = 0x40000000;
	CHECK(run(0xee080f36) == STD_E_OK);	/* invalidate data by address */
	CHECK(run(0xe5910000) == STD_E_OK && core.state.r[0] == 0xe3a02002);
	core.state.r[15] = 0x40000000;
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[2] == 1);
	CHECK(run(0xee080f15) == STD_E_OK);	/* invalidate instructions */
	core.state.r[15] = 0x40000000;
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[2] == 2);
	put(0x2000, 0xe3a02003);
	core.state.r[15] = 0x40000000;
	CHECK(arm926_step(&core) == STD_E_OK && core.state.r[2] == 3);

	core.state.r[0] = 0;
	CHECK(run(0xee030f10) == STD_E_OK);
	CHECK(run(0xe5910000) == STD_E_SEGV && core.state.data_status == 11);
	core.state.r[0] = 3;
	CHECK(run(0xee030f10) == STD_E_OK);
	CHECK(run(0xe5910000) == STD_E_OK && core.state.r[0] == 0xe3a02003);
}
