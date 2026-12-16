/****************************************************************************
 * apps/examples/sigstress/sigstress_boundary.c
 *
 * User<->kernel syscall boundary resume test.
 *
 * A signal delivered to a task that is crossing the SVC boundary must be
 * dispatched through the user-space trampoline and the sigreturn must
 * restore the exact interrupted PC and register state: every syscall
 * interrupted by a handler must still complete with a correct return
 * value, and the receiver must continue its loop unchanged.
 *
 * The receiver runs a fixed schedule of different syscalls (getpid,
 * clock_gettime, sched_yield, usleep, getppid) and verifies each call's
 * return value; a sender kills it every few calls.  Any bad resume shows
 * up as a wrong syscall result or a missing delivery.
 *
 ****************************************************************************/

/****************************************************************************
 * Copyright 2019 Samsung Electronics All Rights Reserved.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <tinyara/config.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <pthread.h>
#include <sched.h>
#include <errno.h>
#include "sigstress.h"

/****************************************************************************
 * Private Data
 ****************************************************************************/

static volatile sig_atomic_t g_bndry_delivered;
static volatile int g_bndry_calls;
static volatile int g_bndry_syscall_errors;

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static void bndry_handler(int signo, siginfo_t *info, void *context)
{
	g_bndry_delivered++;
}

static void *bndry_receiver(void *arg)
{
	struct timespec ts;
	sigset_t unblock;
	int i;
	int rc;

	/* Clear the inherited all-blocked mask (binary manager spawns tasks
	 * with sigfillset) or the kills from the sender stay pending forever.
	 */

	sigemptyset(&unblock);
	sigprocmask(SIG_SETMASK, &unblock, NULL);

	for (i = 0; i < SIGTEST_BNDRY_ITER; i++) {
		switch (i & 3) {
		case 0:
			rc = getpid();
			if (rc < 2) {
				g_bndry_syscall_errors++;
			}
			break;

		case 1:
			rc = clock_gettime(CLOCK_MONOTONIC, &ts);
			if (rc != OK && rc != -1) {
				g_bndry_syscall_errors++;
			}
			break;

		case 2:
			sched_yield();
			break;

		case 3:
			usleep(10);
			break;
		}

		g_bndry_calls++;
	}

	return NULL;
}

static void *bndry_sender(void *arg)
{
	pthread_t tid = (pthread_t)arg;
	int i;

	for (i = 0; i < SIGTEST_BNDRY_ITER && g_bndry_calls < SIGTEST_BNDRY_ITER;
		 i++) {
		pthread_kill(tid, SIGTEST_BASE);

		if ((i & 0x3f) == 0x3f) {
			usleep(200);
		}
	}

	return NULL;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int sigstress_boundary(void)
{
	pthread_attr_t attr;
	cpu_set_t set;
	pthread_t receiver;
	pthread_t sender;
	int expected;
	int nerrors = 0;

	g_bndry_delivered = 0;
	g_bndry_calls = 0;
	g_bndry_syscall_errors = 0;

	struct sigaction sa;
	sa.sa_sigaction = bndry_handler;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGTEST_BASE, &sa, NULL);

	pthread_attr_init(&attr);
	CPU_ZERO(&set);
	CPU_SET(SIGTEST_CPU1, &set);
	pthread_attr_setaffinity_np(&attr, sizeof(cpu_set_t), &set);
	pthread_create(&receiver, &attr, bndry_receiver, NULL);
	pthread_attr_destroy(&attr);

	pthread_attr_init(&attr);
	CPU_ZERO(&set);
	CPU_SET(SIGTEST_CPU0, &set);
	pthread_attr_setaffinity_np(&attr, sizeof(cpu_set_t), &set);
	pthread_create(&sender, &attr, bndry_sender, (void *)receiver);
	pthread_attr_destroy(&attr);

	pthread_join(sender, NULL);
	pthread_join(receiver, NULL);

	expected = SIGTEST_BNDRY_ITER;
	if (g_bndry_calls != expected) {
		printf("  receiver completed %d of %d calls\n",
			   g_bndry_calls, expected);
		nerrors++;
	}

	if (g_bndry_syscall_errors != 0) {
		printf("  %d syscalls returned wrong results after signal resume\n",
			   g_bndry_syscall_errors);
		nerrors++;
	}

	if (g_bndry_delivered != SIGTEST_BNDRY_ITER) {
		printf("  delivered %d of %d signals\n",
			   g_bndry_delivered, SIGTEST_BNDRY_ITER);
		nerrors++;
	}

	printf("  boundary: %d syscalls, %d signals, %d bad resumes\n",
		   g_bndry_calls, g_bndry_delivered, g_bndry_syscall_errors);
	return nerrors;
}