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

#ifndef __APPS_EXAMPLES_SIGSTRESS_SIGSTRESS_H
#define __APPS_EXAMPLES_SIGSTRESS_SIGSTRESS_H

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <tinyara/config.h>
#include <signal.h>

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* Base signal used by the stress tests.  Real-time signals (SIGRTMIN..
 * SIGRTMAX) are used because they queue individually and carry a sigval.
 */

#define SIGTEST_BASE SIGRTMIN

/* Number of distinct real-time signals exercised by the pool test.  On
 * rtl8730e the RT range is SIGRTMIN=32..SIGRTMAX=63, so this is 32:  more
 * than the configured pending-signal pool (16), which is the point.
 */

#define SIGTEST_NRT  (SIGRTMAX - SIGRTMIN + 1)

/* Iteration counts */

#define SIGTEST_MIGR_ITER  2000
#define SIGTEST_BNDRY_ITER 400
#define SIGTEST_SLP_ROUNDS 40

/* Affinity helpers: rtl8730e is a 2-CPU SMP target */

#define SIGTEST_CPU0 0
#define SIGTEST_CPU1 1

/****************************************************************************
 * Public Types
 ****************************************************************************/

struct sigstress_env_s {
	pthread_t tid;                 /* Receiver thread id (== NuttX pid) */
	volatile int progress;         /* Receiver forward progress marker */
};

/****************************************************************************
 * Public Function Prototypes
 ****************************************************************************/

/* Each test returns 0 on pass, or the number of errors detected. */

int sigstress_pool(void);
int sigstress_migrate(void);
int sigstress_migrate1(void);
int sigstress_boundary(void);
int sigstress_nested(void);
int sigstress_sleeping(void);
int sigstress_ps(void);

#endif /* __APPS_EXAMPLES_SIGSTRESS_SIGSTRESS_H */