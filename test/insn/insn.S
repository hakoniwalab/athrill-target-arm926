/* Run one A32 word at the same address in every case. The branch after
 * the slot and the branch target both reach capture without changing flags. */
.syntax unified
.arm
.section .text
.global _start
_start:
	/* All fields: QEMU starts with bit 8 set, which ARMv5 does not have. */
	msr cpsr_fsxc, #0xd3
	ldr r7, =0x101f1000
	mov r0, #0
	str r0, [r7, #0x30]
	mov r0, #1
	str r0, [r7, #0x24]
	mov r0, #0x60
	str r0, [r7, #0x2c]
	ldr r0, =0x301
	str r0, [r7, #0x30]
	ldr r5, =cases
	mov r6, #0
next_case:
	ldr r0, =cases_end
	cmp r5, r0
	beq finish
	ldr r0, =current
	str r5, [r0]
	str r6, [r0, #4]
	ldr r0, =scratch
	ldr r1, =0x87654321
	ldr r2, =0x01010101
	mov r3, #32
fill:
	str r1, [r0], #4
	add r1, r1, r2
	subs r3, r3, #1
	bne fill

	/* LDM with ^ and PC restores SPSR and returns to the slot's branch.
	 * The four orders have their final word at one of these offsets. */
	ldr r0, [r5]
	ldr r1, =0x0e508000
	and r2, r0, r1
	ldr r1, =0x08508000
	cmp r2, r1
	bne prepare
	ldr r1, =scratch
	ldr r2, =slot + 4
	str r2, [r1, #64]
	str r2, [r1, #60]
	str r2, [r1, #72]
	str r2, [r1, #76]
prepare:
	ldr r1, =slot
	str r0, [r1]
	ldr r0, =0x580000d3
	msr spsr_fsxc, r0
	ldr r0, [r5, #4]
	msr cpsr_f, r0
	ldr r6, =0x66666666
	ldr r7, =0x77777777
	ldr r8, =0x88888888
	ldr r9, =0x99999999
	ldr r10, =0xaaaaaaaa
	ldr r11, =0xbbbbbbbb
	ldr r12, =0xcccccccc
	ldr sp, =0x30000
	ldr lr, =scratch + 64
	add r5, r5, #8
	ldmia r5, {r0-r4}
	ldr r5, =0x55555555
	b slot

capture:
	/* A full LDM may have replaced every general register, including SP. */
	ldr sp, =results
	stmia sp, {r0-r3}
	mrs r0, cpsr
	and r0, r0, #0xf8000000
	str r0, [sp, #16]
	ldr r0, =current
	ldmia r0, {r5, r6}
	ldr r7, =0x101f1000
	mov r0, r6
	bl hex
	mov r8, #5
print_results:
	mov r0, #32
	bl putc
	ldr r0, [sp], #4
	bl hex
	subs r8, r8, #1
	bne print_results
	ldr r0, [r5, #28]
	cmp r0, #0
	beq newline
	ldr r1, =scratch
	mov r2, #32
	mov r8, #0
checksum:
	ldr r3, [r1], #4
	add r8, r3, r8, ror #1
	subs r2, r2, #1
	bne checksum
	mov r0, #32
	bl putc
	mov r0, r8
	bl hex
newline:
	mov r0, #10
	bl putc
	add r5, r5, #32
	add r6, r6, #1
	b next_case
finish:
	mov r0, #'e'
	bl putc
	mov r0, #'n'
	bl putc
	mov r0, #'d'
	bl putc
	mov r0, #10
	bl putc
stop:
	b stop

hex:
	mov r4, lr
	mov r1, r0
	mov r2, #8
digit:
	mov r1, r1, ror #28
	and r0, r1, #15
	cmp r0, #10
	addlo r0, r0, #'0'
	addhs r0, r0, #('a' - 10)
	bl putc
	subs r2, r2, #1
	bne digit
	bx r4

putc:
	ldr r3, [r7, #0x18]
	tst r3, #0x20
	bne putc
	str r0, [r7]
	bx lr
.ltorg

.section .slot, "ax"
slot:
	.word 0xe1a00000
	b capture
	.word 0x89abcdef
	mov r0, lr
	b capture

.section .scratch, "aw", %nobits
scratch:
	.space 128

.data
current:
	.space 8
results:
	.space 20

.section .rodata
cases:
#define CASE(name, opcode, flags, r0, r1, r2, r3, r4, store) .word opcode, flags, r0, r1, r2, r3, r4, store
#include "insn_cases.inc"
cases_end:
