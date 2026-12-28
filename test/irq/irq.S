	.syntax unified
	.arm
	.section .text.start, "ax"
	.global _start
_start:
	mrs r3, cpsr
	mrc p15, 0, r4, c1, c0, 0
	msr cpsr_c, #0xd1
	ldr sp, =0xc0004000
	msr cpsr_c, #0xd2
	ldr sp, =0xc0006000
	msr cpsr_c, #0xd3
	ldr sp, =0xc0008000
	ldr r5, =vectors
	ldr r6, =0xffff0000
	mov r7, #16
1:	ldr r8, [r5], #4
	str r8, [r6], #4
	subs r7, r7, #1
	bne 1b
	orr r5, r4, #0x2000
	mcr p15, 0, r5, c1, c0, 0
	str r4, [sp, #-8]!
	bl guest
2:	b 2b

vectors:
	.rept 8
	ldr pc, [pc, #24]
	.endr
	.word fault, fault, fault, fault, fault, fault, irq, fiq

	.text
fault:
	ldr sp, =0xc0002000
	b unexpected

irq:
	stmdb sp!, {r0-r3, r12, lr}
	mrs r1, spsr
	stmdb sp!, {r1, r2}
	sub r0, lr, #4
	@ Sample TIM12 before any compiler-generated handler prologue.
	ldr r1, =0x01c20000
	ldr r1, [r1, #0x10]
	bl handle_irq
	str r0, [sp, #28]
	ldmia sp!, {r1, r2}
	msr spsr_cxsf, r1
	ldmia sp!, {r0-r3, r12, lr}
	movs pc, lr

fiq:
	stmdb sp!, {r0-r3, r12, lr}
	bl handle_fiq
	ldmia sp!, {r0-r3, r12, lr}
	subs pc, lr, #4

	.global wait_for_timer
	.global idle
wait_for_timer:
	ldr r1, =0x01c20000
	ldr r2, =0x400080
	str r2, [r1, #0x20]
	ldr r2, [r1, #0x10]
	ldr r1, =start
	str r2, [r1]
	ldr r0, =fired
idle:
	msr cpsr_c, #0x53
	b idle
	ldr r1, [r0]
	cmp r1, #1
	bne unexpected
	bx lr
