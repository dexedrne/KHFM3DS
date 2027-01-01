@ memcpy, memcmp and memset for the ARM11, in front of newlib's (the first definition the link meets): the toolchain's are the small
@ ones, a word at a time and a byte at a time when the two addresses differ in their low bits.  A quarter of the graphics core's
@ time was in them.  tests: tools/n3ds/fast_test.c
	.arch armv6k
	.arm
	.syntax unified
	.text

	.macro FUNC name
	.balign 32
	.global \name
	.type \name, %function
\name:
	.endm

@ void *memcpy(void *d, const void *s, size_t n)
	FUNC memcpy
	cmp r2, #4
	blo .Lc_tiny
	push {r0, r4, lr}
	ands r3, r0, #3
	beq .Lc_dst
	rsb r3, r3, #4                 @ the destination to a word
	sub r2, r2, r3
1:	ldrb r4, [r1], #1
	subs r3, r3, #1
	strb r4, [r0], #1
	bne 1b
.Lc_dst:
	ands r3, r1, #3
	bne .Lc_shift
	subs r2, r2, #32
	blo .Lc_tail
	push {r5-r9}
	pld [r1, #32]
2:	pld [r1, #96]
	ldmia r1!, {r3-r9, lr}
	subs r2, r2, #32
	stmia r0!, {r3-r9, lr}
	bhs 2b
	pop {r5-r9}
.Lc_tail:                              @ r2 = what is left, less 32 (its low five bits are right)
	tst r2, #16
	beq 3f
	ldmia r1!, {r3, r4, r12, lr}
	stmia r0!, {r3, r4, r12, lr}
3:	tst r2, #8
	ldmiane r1!, {r3, r4}
	stmiane r0!, {r3, r4}
	tst r2, #4
	ldrne r3, [r1], #4
	strne r3, [r0], #4
	tst r2, #2
	ldrhne r3, [r1], #2
	strhne r3, [r0], #2
	tst r2, #1
	ldrbne r3, [r1]
	strbne r3, [r0]
	pop {r0, r4, pc}

	.macro SHIFTED by
	push {r5-r9}
	bic r1, r1, #3
	ldr r12, [r1], #4
	subs r2, r2, #16
	blo 5f
4:	pld [r1, #64]
	ldmia r1!, {r4-r7}
	mov r3, r12, lsr #(8 * \by)
	orr r3, r3, r4, lsl #(32 - 8 * \by)
	mov r4, r4, lsr #(8 * \by)
	orr r4, r4, r5, lsl #(32 - 8 * \by)
	mov r5, r5, lsr #(8 * \by)
	orr r5, r5, r6, lsl #(32 - 8 * \by)
	mov r6, r6, lsr #(8 * \by)
	orr r6, r6, r7, lsl #(32 - 8 * \by)
	mov r12, r7
	subs r2, r2, #16
	stmia r0!, {r3-r6}
	bhs 4b
5:	adds r2, r2, #12               @ words left
	bmi 7f
6:	ldr r4, [r1], #4
	mov r3, r12, lsr #(8 * \by)
	orr r3, r3, r4, lsl #(32 - 8 * \by)
	mov r12, r4
	subs r2, r2, #4
	str r3, [r0], #4
	bpl 6b
7:	add r2, r2, #4
	sub r1, r1, #(4 - \by)         @ the next byte not copied
	pop {r5-r9}
	b .Lc_rest
	.endm

.Lc_shift:                             @ the source is \by bytes past a word: two loads make a store.  n may be under 4 here
	cmp r2, #4
	blo .Lc_rest
	cmp r3, #2
	beq .Lc_two
	bhi .Lc_three
	SHIFTED 1
.Lc_two:
	SHIFTED 2
.Lc_three:
	SHIFTED 3
.Lc_rest:
	cmp r2, #0
	popeq {r0, r4, pc}
8:	ldrb r3, [r1], #1
	subs r2, r2, #1
	strb r3, [r0], #1
	bne 8b
	pop {r0, r4, pc}
.Lc_tiny:
	cmp r2, #0
	bxeq lr
	mov r12, r0
9:	ldrb r3, [r1], #1
	subs r2, r2, #1
	strb r3, [r12], #1
	bne 9b
	bx lr
	.size memcpy, . - memcpy

@ int memcmp(const void *a, const void *b, size_t n)
	FUNC memcmp
	orr r3, r0, r1
	tst r3, #3
	bne .Lm_bytes
	subs r2, r2, #4
	blo .Lm_few
	ldr r3, [r0], #4               @ most differ in the first word or not at all
	ldr r12, [r1], #4
	cmp r3, r12
	bne .Lm_word
	subs r2, r2, #16
	blo .Lm_words
	push {r4-r9}
1:	pld [r0, #64]
	ldmia r0!, {r3-r6}
	ldmia r1!, {r7-r9, r12}
	cmp r3, r7
	cmpeq r4, r8
	cmpeq r5, r9
	cmpeq r6, r12
	bne 2f
	subs r2, r2, #16
	bhs 1b
	pop {r4-r9}
	b .Lm_words
2:	pop {r4-r9}                    @ one of these four words: again, one by one
	sub r0, r0, #16
	sub r1, r1, #16
	mov r2, #0
.Lm_words:                             @ r2 = bytes left - 16
	adds r2, r2, #12
	bmi 4f
3:	ldr r3, [r0], #4
	ldr r12, [r1], #4
	cmp r3, r12
	bne .Lm_word
	subs r2, r2, #4
	bpl 3b
4:	add r2, r2, #4
	b .Lm_bytes
.Lm_few:
	add r2, r2, #4
.Lm_bytes:
	cmp r2, #0
	beq 6f
5:	ldrb r3, [r0], #1
	ldrb r12, [r1], #1
	subs r3, r3, r12
	bne 7f
	subs r2, r2, #1
	bne 5b
6:	mov r0, #0
	bx lr
7:	mov r0, r3
	bx lr
.Lm_word:                              @ the first byte that differs decides: the words turned round compare that way
	rev r3, r3
	rev r12, r12
	cmp r3, r12
	movhi r0, #1
	mvnlo r0, #0
	bx lr
	.size memcmp, . - memcmp

@ void *memset(void *d, int c, size_t n)
	FUNC memset
	cmp r2, #4
	mov r12, r0
	blo 5f
	and r1, r1, #255
	orr r1, r1, r1, lsl #8
	orr r1, r1, r1, lsl #16
	ands r3, r0, #3
	beq 2f
	rsb r3, r3, #4
	sub r2, r2, r3
1:	subs r3, r3, #1
	strb r1, [r12], #1
	bne 1b
2:	subs r2, r2, #32
	blo 4f
	push {r4-r9}
	mov r3, r1
	mov r4, r1
	mov r5, r1
	mov r6, r1
	mov r7, r1
	mov r8, r1
	mov r9, r1
3:	subs r2, r2, #32
	stmia r12!, {r1, r3-r9}
	bhs 3b
	pop {r4-r9}
4:	mov r3, r1
	tst r2, #16
	stmiane r12!, {r1, r3}
	stmiane r12!, {r1, r3}
	tst r2, #8
	stmiane r12!, {r1, r3}
	tst r2, #4
	strne r1, [r12], #4
	and r2, r2, #3
5:	cmp r2, #0
	bxeq lr
6:	subs r2, r2, #1
	strb r1, [r12], #1
	bne 6b
	bx lr
	.size memset, . - memset

@ 2026-12-31: the game's 4 x 4 products (the PS2 had a processor for them): 17 % of its core in the First District's crowd.  The compiler's were 174
@ instructions of which each waited for the one before; this chip takes a product or a sum a cycle but gives it back after eight, so two rows are worked
@ side by side, eight sums under way.  The same products and sums in the same order, so the same bits.  test: KH1_N3DS_MTXTEST=1 (mtxtest.h)
	.fpu vfpv2
	.eabi_attribute 28, 1

@ void sceVu0MulMatrix(float (*d)[4], float (*a)[4], float (*b)[4]): row i of d = row i of b through a.  d may be a or b
	FUNC sceVu0MulMatrix
	vpush {d8-d15}
	vldmia r1, {s16-s31}
	pld [r2, #32]
	.rept 2
	vldmia r2!, {s0-s7}
	vmul.f32 s8, s16, s0
	vmul.f32 s9, s17, s0
	vmul.f32 s10, s18, s0
	vmul.f32 s11, s19, s0
	vmul.f32 s12, s16, s4
	vmul.f32 s13, s17, s4
	vmul.f32 s14, s18, s4
	vmul.f32 s15, s19, s4
	vmla.f32 s8, s20, s1
	vmla.f32 s9, s21, s1
	vmla.f32 s10, s22, s1
	vmla.f32 s11, s23, s1
	vmla.f32 s12, s20, s5
	vmla.f32 s13, s21, s5
	vmla.f32 s14, s22, s5
	vmla.f32 s15, s23, s5
	vmla.f32 s8, s24, s2
	vmla.f32 s9, s25, s2
	vmla.f32 s10, s26, s2
	vmla.f32 s11, s27, s2
	vmla.f32 s12, s24, s6
	vmla.f32 s13, s25, s6
	vmla.f32 s14, s26, s6
	vmla.f32 s15, s27, s6
	vmla.f32 s8, s28, s3
	vmla.f32 s9, s29, s3
	vmla.f32 s10, s30, s3
	vmla.f32 s11, s31, s3
	vmla.f32 s12, s28, s7
	vmla.f32 s13, s29, s7
	vmla.f32 s14, s30, s7
	vmla.f32 s15, s31, s7
	vstmia r0!, {s8-s15}
	.endr
	vpop {d8-d15}
	bx lr

@ void sceVu0ApplyMatrix(float *d, float (*m)[4], float *v): d = v through m.  d may be v or a row of m
	FUNC sceVu0ApplyMatrix
	vldmia r2, {s4-s7}
	vldmia r1!, {s0-s3}
	vldmia r1!, {s12-s15}
	vmul.f32 s8, s0, s4
	vmul.f32 s9, s1, s4
	vmul.f32 s10, s2, s4
	vmul.f32 s11, s3, s4
	vldmia r1!, {s0-s3}
	vmla.f32 s8, s12, s5
	vmla.f32 s9, s13, s5
	vmla.f32 s10, s14, s5
	vmla.f32 s11, s15, s5
	vldmia r1, {s12-s15}
	vmla.f32 s8, s0, s6
	vmla.f32 s9, s1, s6
	vmla.f32 s10, s2, s6
	vmla.f32 s11, s3, s6
	vmla.f32 s8, s12, s7
	vmla.f32 s9, s13, s7
	vmla.f32 s10, s14, s7
	vmla.f32 s11, s15, s7
	vstmia r0, {s8-s11}
	bx lr

@ void kh1_mtx_apply1(float *d, float (*m)[4], const float *v): the same for a place (v's fourth taken as 1)
	FUNC kh1_mtx_apply1
	vldmia r2, {s4-s6}
	vldmia r1!, {s0-s3}
	vldmia r1!, {s12-s15}
	vmul.f32 s8, s0, s4
	vmul.f32 s9, s1, s4
	vmul.f32 s10, s2, s4
	vmul.f32 s11, s3, s4
	vldmia r1!, {s0-s3}
	vmla.f32 s8, s12, s5
	vmla.f32 s9, s13, s5
	vmla.f32 s10, s14, s5
	vmla.f32 s11, s15, s5
	vldmia r1, {s12-s15}
	vmla.f32 s8, s0, s6
	vmla.f32 s9, s1, s6
	vmla.f32 s10, s2, s6
	vmla.f32 s11, s3, s6
	vadd.f32 s8, s8, s12
	vadd.f32 s9, s9, s13
	vadd.f32 s10, s10, s14
	vadd.f32 s11, s11, s15
	vstmia r0, {s8-s11}
	bx lr

@ void sceVu0CopyMatrix(float (*d)[4], float (*s)[4])
	FUNC sceVu0CopyMatrix
	push {r4-r9}
	ldmia r1!, {r2-r9}
	stmia r0!, {r2-r9}
	ldmia r1, {r2-r9}
	stmia r0, {r2-r9}
	pop {r4-r9}
	bx lr
