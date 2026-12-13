/* SPDX-License-Identifier: GPL-2.0+ */
/* Courbet CPU0 EL1 only. U-Boot uses identity-mapped DRAM. Enter with
 * caches cleaned, MMU/D-cache off and interrupts masked. PSCI returns
 * the context pointer in x0 on a power-down resume. No stack until then.
 */
#include <linux/linkage.h>

ENTRY(courbet_cpu_suspend)
	sub	sp, sp, #192
	stp	x18, x19, [sp, #0]
	stp	x20, x21, [sp, #16]
	stp	x22, x23, [sp, #32]
	stp	x24, x25, [sp, #48]
	stp	x26, x27, [sp, #64]
	stp	x28, x29, [sp, #80]
	str	x30, [sp, #96]
	mrs	x4, sctlr_el1
	mrs	x5, tcr_el1
	stp	x4, x5, [sp, #112]
	mrs	x4, ttbr0_el1
	mrs	x5, ttbr1_el1
	stp	x4, x5, [sp, #128]
	mrs	x4, mair_el1
	mrs	x5, vbar_el1
	stp	x4, x5, [sp, #144]
	mrs	x4, cpacr_el1
	mrs	x5, cntkctl_el1
	stp	x4, x5, [sp, #160]
	mrs	x4, tpidr_el1
	mrs	x5, sp_el0
	stp	x4, x5, [sp, #176]
	mov	x3, sp
	adr	x2, .Ldc_resume
	mov	x1, #3
	movk	x1, #0x4000, lsl #16
	mov	x0, #1
	movk	x0, #0xc400, lsl #16
	dsb	sy
	smc	#0
	/* Denied, unsupported or an interrupt already pending. */
	b	.Ldc_return

	.balign 64
.Ldc_resume:
	msr	daifset, #0xf
	msr	spsel, #1
	mov	sp, x0
	ldp	x4, x5, [sp, #176]
	msr	tpidr_el1, x4
	msr	sp_el0, x5
	ldp	x4, x5, [sp, #160]
	msr	cpacr_el1, x4
	msr	cntkctl_el1, x5
	ldp	x4, x5, [sp, #144]
	msr	mair_el1, x4
	msr	vbar_el1, x5
	ldp	x4, x5, [sp, #128]
	msr	ttbr0_el1, x4
	msr	ttbr1_el1, x5
	ldp	x4, x5, [sp, #112]
	msr	tcr_el1, x5
	isb
	tlbi	vmalle1
	ic	iallu
	dsb	sy
	isb
	msr	sctlr_el1, x4
	isb
	mov	x0, #1
.Ldc_return:
	ldp	x18, x19, [sp, #0]
	ldp	x20, x21, [sp, #16]
	ldp	x22, x23, [sp, #32]
	ldp	x24, x25, [sp, #48]
	ldp	x26, x27, [sp, #64]
	ldp	x28, x29, [sp, #80]
	ldr	x30, [sp, #96]
	add	sp, sp, #192
	ret
ENDPROC(courbet_cpu_suspend)
