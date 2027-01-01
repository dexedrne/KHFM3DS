/* Forced into the few shared files that need it on newlib (tools/n3ds/build.py UNIT): what glibc has and newlib does not,
 * and newlib's own names that clash with the port's. */
#pragma once
#include <sys/types.h>
#undef quad /* newlib: a macro for quad_t; b3870mesh.h has a member of that name */
#include <time.h>
#include <unistd.h>
#define fork() (-1) /* KH1_HOST_FORK: not there */
#ifndef CLOCK_THREAD_CPUTIME_ID
#define CLOCK_THREAD_CPUTIME_ID CLOCK_MONOTONIC
#endif
#ifndef CLOCK_PROCESS_CPUTIME_ID
#define CLOCK_PROCESS_CPUTIME_ID CLOCK_MONOTONIC
#endif
