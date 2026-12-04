/****************************************************************************
 * apps/examples/sigstress/sigstress_sleeping.c
 *
 * Signal-to-sleeping-task test.
 *
 * Exercises the delivery path for a TCB that is blocked in a sleep state
 * (sem_wait) when the signal arrives: the cross-CPU pause/patch path only
 * stops running tasks, so a signal aimed at a sleeping task must be
 * delivered on wake via the pending/armed path, exactly once per kill.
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
#include <semaphore.h>
#include "sigstress.h"

/****************************************************************************
 * Private Data
 ****************************************************************************/

static sem_t g_slp_sem;
static volatile sig_atomic_t g_slp_delivered;
static volatile sig_atomic_t g_slp_woke;

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static void slp_handler(int signo, siginfo_t *info, void *context)
{
	g_slp_delivered++;
}

static void *slp_receiver(void *arg)
{
	sigset_t unblock;
	int r;

	/* Clear the inherited all-blocked mask (binary manager spawns tasks
	 * with sigfillset) or the kills from the sender stay pending forever.
	 */

	sigemptyset(&unblock);
	sigprocmask(SIG_SETMASK, &unblock, NULL);

	for (r = 0; r < SIGTEST_SLP_ROUNDS; r++) {
		while (sem_wait(&g_slp_sem) != 0) {
			;  /* EINTR retry */
		}

		g_slp_woke++;
	}

	return NULL;
}

static void *slp_sender(void *arg)
{
	pthread_t tid = (pthread_t)arg;
	int r;

	for (r = 0; r < SIGTEST_SLP_ROUNDS; r++) {
		usleep(2000);            /* receiver is asleep in sem_wait now */
		pthread_kill(tid, SIGTEST_BASE);
		usleep(2000);            /* give the delivery a chance to land  */
		sem_post(&g_slp_sem);
	}

	return NULL;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int sigstress_sleeping(void)
{
	pthread_attr_t attr;
	cpu_set_t set;
	pthread_t receiver;
	pthread_t sender;
	int expected;
	int nerrors = 0;

	g_slp_delivered = 0;
	g_slp_woke = 0;

	if (sem_init(&g_slp_sem, 0, 0) != 0) {
		printf("  sem_init failed\n");
		return 1;
	}

	struct sigaction sa;
	sa.sa_sigaction = slp_handler;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGTEST_BASE, &sa, NULL);

	pthread_attr_init(&attr);
	CPU_ZERO(&set);
	CPU_SET(SIGTEST_CPU1, &set);
	pthread_attr_setaffinity_np(&attr, sizeof(cpu_set_t), &set);
	pthread_create(&receiver, &attr, slp_receiver, NULL);
	pthread_attr_destroy(&attr);

	pthread_attr_init(&attr);
	CPU_ZERO(&set);
	CPU_SET(SIGTEST_CPU0, &set);
	pthread_attr_setaffinity_np(&attr, sizeof(cpu_set_t), &set);
	pthread_create(&sender, &attr, slp_sender, (void *)receiver);
	pthread_attr_destroy(&attr);

	pthread_join(sender, NULL);
	pthread_join(receiver, NULL);
	sem_destroy(&g_slp_sem);

	expected = SIGTEST_SLP_ROUNDS;
	if (g_slp_delivered != expected) {
		printf("  delivered %d of %d signals to sleeping task\n",
			   g_slp_delivered, expected);
		nerrors++;
	}

	if (g_slp_woke != expected) {
		printf("  receiver woke %d of %d rounds\n", g_slp_woke, expected);
		nerrors++;
	}

	printf("  sleeping: %d kills, %d delivered, %d wakes\n",
		   expected, g_slp_delivered, g_slp_woke);
	return nerrors;
}