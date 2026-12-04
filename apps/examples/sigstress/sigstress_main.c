/****************************************************************************
 * apps/examples/sigstress/sigstress_main.c
 *
 * Regression suite for signal delivery under SMP and loadable/protected
 * builds on rtl8730e (dual-core ARMv7-A).
 *
 * Each sub-test targets one known failure class:
 *
 *   pool      - pending-signal pool exhaustion must not drop queued signals
 *   migrate   - cross-CPU arming + task migration must not strand a signal
 *   boundary  - sigreturn must restore exact PC after user<->kernel switches
 *   nested    - handler-initiated nested delivery must work
 *   sleeping  - signals aimed at sleeping tasks must deliver exactly once
 *   ps        - ps/procfs must survive short/empty stat lines at idle
 *
 * Usage (TASH):
 *   sigstress            - run all tests
 *   sigstress <name>     - run one test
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
#include "sigstress.h"

/****************************************************************************
 * Private Types
 ****************************************************************************/

struct sigstress_case_s {
	const char *name;
	int (*run)(void);
};

/****************************************************************************
 * Private Data
 ****************************************************************************/

static const struct sigstress_case_s g_sigstress_cases[] = {
	{"pool", sigstress_pool},
	{"migrate", sigstress_migrate},
	{"migrate1", sigstress_migrate1},
	{"boundary", sigstress_boundary},
	{"nested", sigstress_nested},
	{"sleeping", sigstress_sleeping},
	{"ps", sigstress_ps},
};

#define SIGSTRESS_NCASES (sizeof(g_sigstress_cases) / sizeof(g_sigstress_cases[0]))

/****************************************************************************
 * Public Functions
 ****************************************************************************/

#ifdef CONFIG_BUILD_KERNEL
int main(int argc, FAR char *argv[])
#else
int sigstress_main(int argc, char *argv[])
#endif
{
	int total_errors = 0;
	int i;

	printf("\n=== sigstress: signal delivery regression suite ===\n");

	if (argc > 1) {
		if (strcmp(argv[1], "all") == 0 || strcmp(argv[1], "-h") == 0) {
			argv[1] = NULL;   /* "all" is the default behavior */
			argc = 1;
		}
	}

	if (argc > 1) {
		for (i = 0; i < (int)SIGSTRESS_NCASES; i++) {
			if (strcmp(g_sigstress_cases[i].name, argv[1]) == 0) {
				int nerrors = g_sigstress_cases[i].run();
				total_errors += nerrors;
				printf("SIGSTRESS %s: %s (nerrors=%d)\n",
					   g_sigstress_cases[i].name,
					   nerrors == 0 ? "PASS" : "FAIL", nerrors);
				return nerrors == 0 ? 0 : 1;
			}
		}

		printf("sigstress: unknown test '%s'\n", argv[1]);
		printf("available tests: pool migrate migrate1 boundary nested sleeping ps\n");
		return 2;
	}

	for (i = 0; i < (int)SIGSTRESS_NCASES; i++) {
		int nerrors = g_sigstress_cases[i].run();
		total_errors += nerrors;
		printf("SIGSTRESS %s: %s (nerrors=%d)\n",
			   g_sigstress_cases[i].name,
			   nerrors == 0 ? "PASS" : "FAIL", nerrors);
	}

	printf("SIGSTRESS SUMMARY: %s (nerrors=%d)\n",
		   total_errors == 0 ? "PASS" : "FAIL", total_errors);

	return total_errors == 0 ? 0 : 1;
}