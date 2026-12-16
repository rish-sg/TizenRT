/****************************************************************************
 * apps/examples/sigstress/sigstress_ps.c
 *
 * ps/procfs robustness test.
 *
 * Regression for the ps hard fault (dfar=0x24) at boot/idle: this libc's
 * strtok_r() returns NULL without writing *saveptr when no token remains,
 * so chained-saveptr parsing of short /proc/<pid>/stat lines dereferenced
 * uninitialized stack garbage.  Run ps against the idle system (many short
 * lines): it must return cleanly instead of faulting.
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
#include <apps/system/utils.h>
#include "sigstress.h"

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int sigstress_ps(void)
{
	char *psargv[2];
	int rc;
	int nerrors = 0;

	psargv[0] = (char *)"ps";
	psargv[1] = NULL;

	rc = utils_ps(1, psargv);
	if (rc != 0) {
		printf("  utils_ps returned %d\n", rc);
		nerrors++;
	}

	printf("  ps: rc=%d\n", rc);
	return nerrors;
}