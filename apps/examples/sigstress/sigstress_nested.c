/****************************************************************************
 * apps/examples/sigstress/sigstress_nested.c
 *
 * Handler-nesting test.
 *
 * The stock ostest signest phase reports "Total nested 0": its scheme
 * never actually nests.  This test creates a true nested delivery: the
 * handler for SIGRTMIN raises SIGRTMIN+1 from inside the handler, and the
 * second handler must run while the first is still on the stack.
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
#include <signal.h>
#include <errno.h>
#include "sigstress.h"

/****************************************************************************
 * Private Data
 ****************************************************************************/

static volatile int g_nested_depth;
static volatile sig_atomic_t g_nested_inner_hits;
static volatile sig_atomic_t g_nested_outer_hits;

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static void nested_inner_handler(int signo, siginfo_t *info, void *context)
{
	g_nested_inner_hits++;
}

static void nested_outer_handler(int signo, siginfo_t *info, void *context)
{
	g_nested_depth++;

	if (g_nested_depth == 1) {
		/* Deliver a second signal from inside the handler: the inner
		 * handler must run before this handler returns (true nesting).
		 */

		if (raise(SIGRTMIN + 1) != 0) {
			printf("  raise(SIGRTMIN+1) failed: %d\n", errno);
		}
	}

	g_nested_outer_hits++;
	g_nested_depth--;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int sigstress_nested(void)
{
	struct sigaction sa;
	sigset_t unblock;
	int nerrors = 0;

	/* Tasks spawned through the binary manager run with all signals
	 * blocked (sigfillset).  Clear the mask or every signal stays
	 * pending forever.
	 */

	sigemptyset(&unblock);
	sigprocmask(SIG_SETMASK, &unblock, NULL);

	g_nested_depth = 0;
	g_nested_inner_hits = 0;
	g_nested_outer_hits = 0;

	sa.sa_flags = SA_SIGINFO | SA_NODEFER;
	sa.sa_sigaction = nested_outer_handler;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGRTMIN, &sa, NULL);

	sa.sa_sigaction = nested_inner_handler;
	sigaction(SIGRTMIN + 1, &sa, NULL);

	raise(SIGRTMIN);

	if (g_nested_outer_hits != 1) {
		printf("  outer handler ran %d times, expected 1\n",
			   g_nested_outer_hits);
		nerrors++;
	}

	if (g_nested_inner_hits != 1) {
		printf("  inner handler ran %d times, expected 1 "
			   "(nested delivery lost)\n", g_nested_inner_hits);
		nerrors++;
	}

	if (g_nested_depth != 0) {
		printf("  handler nesting unbalanced, depth=%d\n", g_nested_depth);
		nerrors++;
	}

	printf("  nested: outer=%d inner=%d\n",
		   g_nested_outer_hits, g_nested_inner_hits);
	return nerrors;
}