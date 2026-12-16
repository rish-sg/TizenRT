/****************************************************************************
 * apps/examples/sigstress/sigstress_migrate.c
 *
 * Cross-CPU arming + task migration test.
 *
 * Regression for the stranded-signal failure: a signal posted from one CPU
 * arms rtcb->sigdeliver on a task running on another CPU, but the deferred
 * cross-CPU context patch cannot always land on a frame the task will
 * restore, especially after the task migrated CPUs between the arm and the
 * patch.  The signal then stays stranded on sigpendactionq and blocks all
 * later deliveries to that task.
 *
 * Receiver runs pinned to CPU1 in a tight syscall (getpid) storm.  A
 * sender on CPU0 kills it SIGTEST_MIGR_ITER times while a migrator flips
 * the receiver's affinity.  Every signal must be delivered and the
 * receiver must make full forward progress (no stall / no lost count).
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
#include <pthread.h>
#include <sched.h>
#include "sigstress.h"

/****************************************************************************
 * Private Data
 ****************************************************************************/

static volatile sig_atomic_t g_migr_delivered;
static volatile sig_atomic_t g_migr_sent;
static volatile sig_atomic_t g_migr_sent_done;
static volatile int g_migr_done;
static volatile int g_migr_kill_errors;

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static void migr_handler(int signo, siginfo_t *info, void *context)
{
	g_migr_delivered++;
}

static void *migr_receiver(void *arg)
{
	struct sigstress_env_s *env = (struct sigstress_env_s *)arg;
	sigset_t unblock;
	int i;

	/* Clear the inherited all-blocked mask (binary manager spawns tasks
	 * with sigfillset) or the kills from the sender stay pending forever.
	 */

	sigemptyset(&unblock);
	sigprocmask(SIG_SETMASK, &unblock, NULL);

	for (i = 0; i < SIGTEST_MIGR_ITER; i++) {
		/* Syscall storm: each getpid() enters and leaves the kernel via
		 * the SVC boundary that signal trampolines must preserve.
		 */

		if (getpid() < 2) {
			env->progress = -1;
			g_migr_done = 1;
			return NULL;
		}

		env->progress = i;

		if ((i & 0x3f) == 0x3f) {
			sched_yield();
		}
	}

	/* Drain phase: the cross-CPU kill (pause + SGI + patch handshake) is
	 * much more expensive than one getpid(), so the sender cannot keep up
	 * with the progress loop and the receiver would otherwise exit with
	 * most kills unsent.  Keep the syscall storm running until the sender
	 * has fired all kills and every one of them has been delivered: each
	 * kill's action drains when the armed trampoline runs on this thread.
	 * Bounded so a broken kernel reports FAIL instead of hanging.
	 */

	for (i = 0; i < 200000 && (!g_migr_sent_done ||
				  g_migr_delivered < g_migr_sent); i++) {
		getpid();
	}

	g_migr_done = 1;
	return NULL;
}

static void *migr_sender(void *arg)
{
	pthread_t tid = (pthread_t)arg;
	int i;
	int flushes;

	for (i = 0; i < SIGTEST_MIGR_ITER && !g_migr_done; i++) {
		if (pthread_kill(tid, SIGTEST_BASE) != 0) {
			g_migr_kill_errors++;
		} else {
			g_migr_sent++;
		}

		if ((i & 0x7f) == 0x7f) {
			usleep(100);
		}
	}

	g_migr_sent_done = 1;

	/* Flush phase: kills that landed while the receiver was in user mode
	 * were dropped without arming (no frame to patch) and drained by the
	 * next armed trampoline instead.  A kill can therefore trail its
	 * delivery; keep killing until the receiver has drained every
	 * outstanding one (it stays in the getpid storm, so retries land on
	 * a syscall frame within a few attempts).  Only successful kills are
	 * counted as sent, so the invariant stays exactly delivered == sent:
	 * no loss and no overshoot past the kill the receiver last saw.
	 */

	for (flushes = 0;
	     flushes < SIGTEST_MIGR_ITER &&
	     g_migr_delivered < g_migr_sent && !g_migr_done;
	     flushes++) {
		if (pthread_kill(tid, SIGTEST_BASE) == 0) {
			g_migr_sent++;
		}

		usleep(50);
	}

	return NULL;
}

static void *migr_mover(void *arg)
{
	pthread_t tid = (pthread_t)arg;
	cpu_set_t set;
	int cpu = SIGTEST_CPU0;

	while (!g_migr_done) {
		CPU_ZERO(&set);
		CPU_SET(cpu, &set);
		pthread_setaffinity_np(tid, sizeof(cpu_set_t), &set);
		cpu = (cpu == SIGTEST_CPU0) ? SIGTEST_CPU1 : SIGTEST_CPU0;
		usleep(200);
	}

	return NULL;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

static int migr_run(int use_mover)
{
	struct sigstress_env_s env;
	struct sigaction sa;
	pthread_attr_t attr;
	cpu_set_t set;
	pthread_t receiver;
	pthread_t sender;
	pthread_t mover;
	int expected;
	int nerrors = 0;

	memset(&env, 0, sizeof(env));
	g_migr_delivered = 0;
	g_migr_sent = 0;
	g_migr_sent_done = 0;
	g_migr_done = 0;
	g_migr_kill_errors = 0;

	sa.sa_sigaction = migr_handler;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGTEST_BASE, &sa, NULL);

	/* Receiver pinned to CPU1 */

	pthread_attr_init(&attr);
	CPU_ZERO(&set);
	CPU_SET(SIGTEST_CPU1, &set);
	pthread_attr_setaffinity_np(&attr, sizeof(cpu_set_t), &set);
	pthread_create(&receiver, &attr, migr_receiver, &env);
	pthread_attr_destroy(&attr);

	/* Senders on CPU0 */

	pthread_attr_init(&attr);
	CPU_ZERO(&set);
	CPU_SET(SIGTEST_CPU0, &set);
	pthread_attr_setaffinity_np(&attr, sizeof(cpu_set_t), &set);
	pthread_create(&sender, &attr, migr_sender, (void *)receiver);

	if (use_mover) {
		pthread_create(&mover, &attr, migr_mover, (void *)receiver);
	}

	pthread_attr_destroy(&attr);

	pthread_join(sender, NULL);

	if (use_mover) {
		pthread_join(mover, NULL);
	}

	pthread_join(receiver, NULL);

	expected = SIGTEST_MIGR_ITER;
	if (g_migr_sent < expected) {
		printf("  sender stopped after %d of %d kills\n",
			   g_migr_sent, expected);
		nerrors++;
	}

	if (g_migr_delivered != g_migr_sent) {
		printf("  delivered %d of %d sent signals\n",
			   g_migr_delivered, g_migr_sent);
		nerrors++;
	}

	if (env.progress != expected - 1) {
		printf("  receiver stalled at iteration %d of %d\n",
			   env.progress, expected - 1);
		nerrors++;
	}

	if (g_migr_kill_errors != 0) {
		printf("  %d kills returned an error\n", g_migr_kill_errors);
		nerrors++;
	}

	printf("  migrate%s: delivered %d/%d, sent %d, progress %d/%d, "
		   "kill errors %d\n",
		   use_mover ? "" : "1",
		   g_migr_delivered, expected, g_migr_sent, env.progress,
		   expected - 1, g_migr_kill_errors);
	return nerrors;
}

int sigstress_migrate(void)
{
	return migr_run(1);
}

/* migrate1: identical to migrate but without the affinity-flipping
 * migrator thread.  Isolates the cross-CPU pause arming from the task
 * migration churn: if migrate1 passes while migrate fails, the
 * interaction between scheduler-initiated task migration and the signal
 * arming path is at fault; if migrate1 also fails, the plain cross-CPU
 * arming path is.
 */

int sigstress_migrate1(void)
{
	return migr_run(0);
}