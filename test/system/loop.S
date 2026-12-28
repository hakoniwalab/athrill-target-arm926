.syntax unified
.arm
.text
.global _start
_start:
	/* Domain 0 is a manager. The code and the data share one section. */
	mov r0, #0x40000
	mov r1, #2
	str r1, [r0]
	mcr p15, 0, r0, c2, c0, 0
	mov r0, #3
	mcr p15, 0, r0, c3, c0, 0
	mov r0, #1
	mcr p15, 0, r0, c1, c0, 0
	mov r1, #0x20000
	mov r2, #0
loop:
	ldr r0, [r1]
	bl increment
	str r0, [r1]
	add r2, r2, #1
	cmp r2, #0
	bne loop
increment:
	add r0, r0, #1
	bx lr
