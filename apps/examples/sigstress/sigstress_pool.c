/****************************************************************************
 * apps/examples/sigstress/sigstress_pool.c
 *
 * Pending-signal pool exhaustion test.
 *
 * Regression for the silent-signal-drop bug: when the pending signal pool
 * is exhausted, nxsig_dispatch() returned -EAGAIN and the signal was
 * silently lost.  This test queues 32 distinct real-time signals (more
 * than the 16-entry pool) into a fully masked receiver, then unmasks and
 * verifies every queued sigval arrives.
 *
 * On a tree with the pool restored to 16 plus dynamic pending allocation,
 * all 32 deliveries must arrive.  On the original 4/4 pool (or any tree
 * where exhaustion drops), deliveries are lost and this test fails.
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
#include "sigstress.h"

/****************************************************************************
 * Private Data
 ****************************************************************************/

static volatile sig_atomic_t g_pool_seen[SIGTEST_NRT];
static volatile int g_pool_total;

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static void pool_handler(int signo, siginfo_t *info, void *context)
{
	int idx = info->si_value.sival_int;

	if (idx >= 0 && idx < SIGTEST_NRT) {
		g_pool_seen[idx]++;
	}

	g_pool_total++;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int sigstress_pool(void)
{
	sigset_t blockall;
	sigset_t oldset;
	struct sigaction sa;
	union sigval value;
	int i;
	int nerrors = 0;
	sigset_t unblock;

	/* Tasks spawned through the binary manager run with all signals
	 * blocked (sigfillset).  Clear the mask or every signal stays
	 * pending forever.
	 */

	sigemptyset(&unblock);
	sigprocmask(SIG_SETMASK, &unblock, NULL);

	memset((void *)g_pool_seen, 0, sizeof(g_pool_seen));
	g_pool_total = 0;

	sa.sa_sigaction = pool_handler;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	for (i = 0; i < SIGTEST_NRT; i++) {
		sigaction(SIGRTMIN + i, &sa, NULL);
	}

	/* Block every RT signal so each sigqueue() lands in the pending pool */

	sigemptyset(&blockall);
	for (i = 0; i < SIGTEST_NRT; i++) {
		sigaddset(&blockall, SIGRTMIN + i);
	}

	sigprocmask(SIG_BLOCK, &blockall, &oldset);

	/* Queue SIGTEST_NRT (32) distinct signals: exceeds the 16-entry pool */

	for (i = 0; i < SIGTEST_NRT; i++) {
		value.sival_int = i;
		if (sigqueue(getpid(), SIGRTMIN + i, value) != 0) {
			printf("  sigqueue(signo=%d) failed\n", SIGRTMIN + i);
			nerrors++;
		}
	}

	/* Unblock: every queued signal must now be delivered */

	sigprocmask(SIG_SETMASK, &oldset, NULL);

	for (i = 0; i < SIGTEST_NRT; i++) {
		if (g_pool_seen[i] != 1) {
			printf("  signal %d (value=%d): seen %d times, expected 1\n",
				   SIGRTMIN + i, i, g_pool_seen[i]);
			nerrors++;
		}
	}

	if (g_pool_total != SIGTEST_NRT) {
		printf("  total delivered %d, expected %d\n",
			   g_pool_total, SIGTEST_NRT);
		nerrors++;
	}

	printf("  pool: queued %d, delivered %d\n", SIGTEST_NRT, g_pool_total);
	return nerrors;
}