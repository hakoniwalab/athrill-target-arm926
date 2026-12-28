.syntax unified
.arm
.text
.global _start
_start:
	msr cpsr_fsxc, #0xd3
	ldr sp, =0x3f000
	bl system_main
1:	b 1b

/* Copy the position-independent vector table to both physical destinations. */
.global vectors
vectors:
	ldr pc, [pc, #24]
	ldr pc, [pc, #24]
	ldr pc, [pc, #24]
	ldr pc, [pc, #24]
	ldr pc, [pc, #24]
	ldr pc, [pc, #24]
	ldr pc, [pc, #24]
	ldr pc, [pc, #24]
	.word _start, undefined, supervisor, prefetch, data, _start, irq, fiq

/* probe(cpsr, operation, address, value). The exception handler uses the
 * shared registers until it has restored the caller's SVC stack. */
.global probe
probe:
	push {r4-r11, lr}
	ldr r7, =result
	str sp, [r7, #52]
	mov r4, r1
	mov r1, r2
	mov r9, r0
	mov r0, r3
	ldr r8, =0x88888888
	msr cpsr_c, #0xdf
	mov sp, #0x1000
	mov lr, #0x1100
	msr cpsr_c, #0xd2
	mov sp, #0x2000
	mov lr, #0x2200
	msr cpsr_c, #0xdb
	mov sp, #0x3000
	mov lr, #0x3300
	msr cpsr_c, #0xd7
	mov sp, #0x4000
	mov lr, #0x4400
	msr cpsr_c, #0xd3
	mov sp, #0x5000
	mov lr, #0x5500
	adr r2, operations
	ldr r12, [r2, r4, lsl #2]
	adr r2, success
	msr cpsr_fsxc, r9
	bx r12

operations:
	.word supervisor_call, unknown, breakpoint, execute, load, store
	.word load_update, load_multiple, store_multiple, load_user, store_user
	.word byte_load_user, byte_store_user, cp15_user

supervisor_call:
	svc #1
unknown:
	.word 0xe7f000f0
breakpoint:
	bkpt #1
execute:
	mov r12, r1
	bx r1
load:
	ldr r0, [r1]
	b success
store:
	str r0, [r1]
	b success
load_update:
	ldr r0, [r1, #4]!
	b success
load_multiple:
	ldmia r1!, {r0, pc}
	b success
store_multiple:
	stmia r1!, {r0, r2}
	b success
load_user:
	ldrt r0, [r1], #4
	b success
store_user:
	strt r0, [r1], #4
	b success
byte_load_user:
	ldrbt r0, [r1], #1
	b success
byte_store_user:
	strbt r0, [r1], #1
	b success
cp15_user:
	mrc p15, 0, r0, c0, c0, 0
success:
	svc #2

undefined:
	mov r3, #4
	b capture
supervisor:
	mov r3, #8
	b capture
prefetch:
	mov r3, #12
	b capture
data:
	mov r3, #16
	b capture
irq:
	mov r3, #24
	b capture
fiq:
	mov r3, #28
capture:
	str r3, [r7]
	mrs r5, cpsr
	mrs r6, spsr
	str r5, [r7, #4]
	str r6, [r7, #8]
	str lr, [r7, #12]
	str sp, [r7, #16]
	str r1, [r7, #20]
	str r0, [r7, #24]
	str r8, [r7, #44]
	str r12, [r7, #48]
	mov r5, #0
	mov r6, #0
	cmp r3, #12
	mrceq p15, 0, r5, c5, c0, 1
	cmp r3, #16
	mrceq p15, 0, r5, c5, c0, 0
	mrceq p15, 0, r6, c6, c0, 0
	str r5, [r7, #28]
	str r6, [r7, #32]
	and r9, r9, #31
	cmp r9, #16
	moveq r9, #31
	orr r9, r9, #0xc0
	msr cpsr_c, r9
	str sp, [r7, #36]
	str lr, [r7, #40]
	msr cpsr_c, #0xd3
	ldr sp, [r7, #52]
	pop {r4-r11, pc}

/* Exercise all three exception-return forms with changed flags and banks. */
.global returns
returns:
	push {r4-r8, lr}
	mov r4, sp
	msr cpsr_c, #0xd2
	ldr r5, =0xa00000d3
	msr spsr_fsxc, r5
	adr lr, 1f
	movs pc, lr
1:	mrs r6, cpsr
	str r6, [r0], #4
	msr cpsr_c, #0xd2
	msr spsr_fsxc, r5
	adr lr, 2f
	add lr, lr, #4
	subs pc, lr, #4
2:	mrs r6, cpsr
	str r6, [r0], #4
	msr cpsr_c, #0xd2
	msr spsr_fsxc, r5
	adr r6, 3f
	str r6, [r4, #-4]
	sub r6, r4, #4
	ldmia r6!, {pc}^
3:	mrs r6, cpsr
	str r6, [r0], #4
	msr cpsr_c, #0xdf
	mov r8, #0x7800
	mov sp, #0x7000
	mov lr, #0x7700
	msr cpsr_c, #0xd1
	mov r8, #0x8800
	mov r1, #0x8100
	mov r2, #0x8200
	stmia r0, {r8, sp, lr}^
	add r0, r0, #12
	stmia r0, {r1, r2, r5}
	ldmia r0, {r8, sp, lr}^
	add r0, r0, #12
	stmia r0, {r8, sp, lr}^
	msr cpsr_c, #0xd3
	pop {r4-r8, pc}
.ltorg
