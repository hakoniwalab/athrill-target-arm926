	.syntax unified
	.arm
	.section .text.start, "ax"
	.global _start
_start:
	ldr r0, =0x01d0c000
	/* UART1: eight data bits, transmitter enabled. */
	mov r1, #3
	str r1, [r0, #0x0c]
	ldr r1, =0x6001
	str r1, [r0, #0x30]
	adr r2, message
next:
	ldrb r1, [r2], #1
	cmp r1, #0
	beq idle
	str r1, [r0]
	b next
idle:
	b idle
message:
	.asciz "Hello from ARM926 on Athrill\n"
