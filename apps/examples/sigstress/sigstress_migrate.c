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
			break;
		}

		env->progress = i;

		if ((i & 0x3f) == 0x3f) {
			sched_yield();
		}
	}

	g_migr_done = 1;
	return NULL;
}

static void *migr_sender(void *arg)
{
	pthread_t tid = (pthread_t)arg;
	int i;

	for (i = 0; i < SIGTEST_MIGR_ITER && !g_migr_done; i++) {
		if (pthread_kill(tid, SIGTEST_BASE) != 0) {
			g_migr_kill_errors++;
		}

		if ((i & 0x7f) == 0x7f) {
			usleep(100);
		}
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
	if (g_migr_delivered != expected) {
		printf("  delivered %d of %d signals\n", g_migr_delivered, expected);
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

	printf("  migrate%s: delivered %d/%d, progress %d/%d, kill errors %d\n",
		   use_mover ? "" : "1",
		   g_migr_delivered, expected, env.progress, expected - 1,
		   g_migr_kill_errors);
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