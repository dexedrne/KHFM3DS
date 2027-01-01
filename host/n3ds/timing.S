@ Exact times of named functions, for a test build only (KH1_N3DS_TIMING=1 tools/n3ds/build.py: the link's --wrap sends their callers
@ here).  Every argument register and the stack are as the caller left them when the function runs.
#ifdef KH1_N3DS_TIMING
	.arch armv6k
	.fpu vfpv2
	.arm
	.text
	.macro TIMED name, id
	.global __wrap_\name
	.type __wrap_\name, %function
__wrap_\name:
	push {r0-r3, r12, lr}
	vpush {d0-d7}
	mov r1, lr
	mov r0, #\id
	bl kh1_time_in
	vpop {d0-d7}
	pop {r0-r3, r12, lr}
	bl __real_\name
	push {r0-r3}
	vpush {d0-d3}
	mov r0, #\id
	bl kh1_time_out
	mov r12, r0
	vpop {d0-d3}
	pop {r0-r3}
	bx r12
	.endm
	TIMED kh1_dma_walk, 0
	TIMED func_00181b30, 1
	TIMED func_001b3870, 2
	TIMED func_0011eeb0, 3
	TIMED func_00175b70, 4
	TIMED func_001655e0, 5
	TIMED func_001636d0, 6
	TIMED func_0015ff78, 7
	TIMED kh1_pipes_frame, 8
	TIMED kh1_gsq_wait, 9
	TIMED kh1_n3ds_frame, 10
#endif
