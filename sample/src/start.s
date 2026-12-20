/* SPDX-License-Identifier: MIT */
	.cpu cortex-a9
	.align 4
	.code 32

	.text

	.global _start

	.equ	PAYLOAD_RETURN_MAGIC, 0x4E525452

# r0 = Sysroot buffer paddr
# r2 = PAYLOAD_RETURN_MAGIC to get main's result back, r3 = where to return to
_start:
	# Disable interrupts and enter System mode
	cpsid	aif, #0x1F

	# Keep the return address in r8, main preserves it. 0 parks the CPU.
	ldr	r12, =PAYLOAD_RETURN_MAGIC
	cmp	r2, r12
	movne	r3, #0
	mov	r8, r3

	# Get CPU ID
	mrc	p15, 0, r1, c0, c0, 5
	ands	r1, #0xF

	# The linker script gives each CPU a stack below _stack_end, CPU0 on top
	ldr	r2, =_stack_end
	ldr	r3, =_cpu_stack_size
	mls	r2, r1, r3, r2
	mov	sp, r2

	# CPU0 clears BSS, others wait
	cmp	r1, #0
	bne	wait_bss_init

	# Clear BSS
	ldr	r2, =_bss_start
	ldr	r3, =_bss_end
	mov	r4, #0
1:
	cmp	r2, r3
	beq	bss_clear_done
	str	r4, [r2], #4
	b	1b

bss_clear_done:
	mov	r2, #1
	ldr	r3, =bss_clear_done_flag
	str	r2, [r3]
	sev
	b	b_main

wait_bss_init:
	ldr	r2, =bss_clear_done_flag
2:
	wfe
	ldr	r3, [r2]
	cmp	r3, #0
	beq	2b

b_main:
	# Jump to main(sysroot, cpu_id)
	blx	main

	# Return main's result in r0 to a caller that asked for it
	cmp	r8, #0
	bxne	r8

cpu_park:
	wfi
	b	cpu_park

	.data

bss_clear_done_flag:
	.word 0
