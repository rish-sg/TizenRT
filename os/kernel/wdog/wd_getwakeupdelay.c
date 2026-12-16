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

/********************************************************************************
 * Included Files
 ********************************************************************************/

#include <tinyara/config.h>

#include <tinyara/wdog.h>

#include "wdog/wdog.h"

/********************************************************************************
 * Definitions
 ********************************************************************************/

/********************************************************************************
 * Private Types
 ********************************************************************************/

/********************************************************************************
 * Global Variables
 ********************************************************************************/

/********************************************************************************
 * Private Variables
 ********************************************************************************/

/********************************************************************************
 * Private Functions
 ********************************************************************************/

/********************************************************************************
 * Public Functions
 ********************************************************************************/

/********************************************************************************
 * Name: wd_getwakeupdelay
 *
 * Description:
 *  The function returns the delay of the wdog that is registered as a CPU wakeup
 *  source and will expire soonest.
 *
 * Parameters:
 *	None
 *
 * Return Value:
 *  delay of the wdog that is registered as a CPU wakeup source and will expire soonest.
 *
 ********************************************************************************/

clock_t wd_getwakeupdelay(void)
{
	clock_t delay = 0;
	FAR struct wdog_s *curr;
	irqstate_t flags;
	clock_t now;

	flags = enter_critical_section();
	now = clock_systime_ticks();

	/* Walk the active watchdog list and return the remaining delay of the
	 * wakeup-source watchdog that expires soonest (the list is ordered by
	 * expiry, so the first registered hit wins). */

	for (curr = list_first_entry(&g_wdactivelist, struct wdog_s, node);
	     &curr->node != &g_wdactivelist && curr != NULL;
	     curr = list_next_entry(curr, struct wdog_s, node)) {
		if (WDOG_ISACTIVE(curr) && wd_iswakeupsource(curr)) {
			sclock_t remaining = (sclock_t)(curr->expired - now);

			delay = remaining > 0 ? (clock_t)remaining : 0;
			break;
		}
	}

	leave_critical_section(flags);
	return delay;
}
