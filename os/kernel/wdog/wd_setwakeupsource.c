/****************************************************************************
 *
 * Copyright 2024 Samsung Electronics All Rights Reserved.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing,
 * software distributed under the License is distributed on an
 * "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND,
 * either express or implied. See the License for the specific
 * language governing permissions and limitations under the License.
 *
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <tinyara/config.h>

#include <tinyara/wdog.h>

#include <errno.h>

#include "wdog/wdog.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* Number of watchdogs that can be registered as a wakeup source */

#define CONFIG_SCHED_WAKEUPSOURCE_SLOTS 4

/****************************************************************************
 * Private Type Declarations
 ****************************************************************************/

/****************************************************************************
 * Global Variables
 ****************************************************************************/

/****************************************************************************
 * Private Variables
 ****************************************************************************/

/* Registry of watchdogs registered as CPU wakeup sources */

static FAR struct wdog_s *g_wakeupsource[CONFIG_SCHED_WAKEUPSOURCE_SLOTS];

/****************************************************************************
 * Private Functions
 ****************************************************************************/

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: wd_setwakeupsource
 *
 * Description:
 *   The wd_setwakeupsource function specifies wdog as the wake-up source
 *   to wake the CPU.
 *
 * Parameters:
 *   wdog - ID of the watchdog.
 *
 * Return Value:
 *   Returns OK or ERROR
 *
 ****************************************************************************/

int wd_setwakeupsource(FAR struct wdog_s *wdog)
{
	int i;

	if (!wdog || WDOG_ISACTIVE(wdog)) {
		set_errno(EINVAL);
		return ERROR;
	}

	/* Register the watchdog in the wakeup-source registry (replace an
	 * existing entry; the registry holds a small fixed number of
	 * watchdogs which is sufficient for the system wakeup source). */

	for (i = 0; i < CONFIG_SCHED_WAKEUPSOURCE_SLOTS; i++) {
		if (g_wakeupsource[i] == wdog) {
			return OK;
		}

		if (g_wakeupsource[i] == NULL) {
			g_wakeupsource[i] = wdog;
			return OK;
		}
	}

	set_errno(ENOSPC);
	return ERROR;
}

/****************************************************************************
 * Name: wd_iswakeupsource
 *
 * Description:
 *   Returns true if the given watchdog is registered as a CPU wakeup
 *   source.
 *
 ****************************************************************************/

bool wd_iswakeupsource(FAR struct wdog_s *wdog)
{
	int i;

	for (i = 0; i < CONFIG_SCHED_WAKEUPSOURCE_SLOTS; i++) {
		if (g_wakeupsource[i] == wdog) {
			return true;
		}
	}

	return false;
}
