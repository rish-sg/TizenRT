/****************************************************************************
 * arch/arm/src/armv7-a/arm_sigdiag.c
 *
 * Signal-delivery diagnostic ring buffer.  Records the last few events of
 * the SMP signal arm/deliver path (frame patch, guard refusals, IPI
 * handshakes, trampoline entry/restore) so that a corrupted-restore panic
 * can be attributed to the exact window that produced it.  Intentionally
 * lock-free and cheap: entries may tear under rare races, which is
 * acceptable for diagnostics.
 *
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <tinyara/config.h>

#include <stdint.h>
#include <debug.h>

#include <tinyara/irq.h>
#include <tinyara/arch.h>

#include "arm_internal.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

#define SIGDIAG_N 64

/****************************************************************************
 * Private Types
 ****************************************************************************/

struct sigdiag_entry_s {
	uint32_t seq;
	uint32_t cpu;
	uint32_t ev;
	uint32_t a;
	uint32_t b;
	uint32_t c;
};

/****************************************************************************
 * Private Data
 ****************************************************************************/

static struct sigdiag_entry_s g_sigdiag[SIGDIAG_N];
static volatile uint32_t g_sigdiag_idx;
static volatile bool g_sigdiag_dumping;

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: arm_sigdiag
 *
 * Description:
 *   Record one diagnostic event.  Safe to call from any context.
 *
 ****************************************************************************/

void arm_sigdiag(int ev, uintptr_t a, uintptr_t b, uintptr_t c)
{
	irqstate_t flags;
	uint32_t i;

	/* Recording is suppressed while a crash dump prints the ring: the
	 * dump must describe the window that led to the fault, and events
	 * appended while the (slow) console dump runs would both extend the
	 * printed sequence forever and bury the pre-fault history.
	 */

	if (g_sigdiag_dumping) {
		return;
	}

	flags = up_irq_save();
	i = g_sigdiag_idx++;

	i %= SIGDIAG_N;
	g_sigdiag[i].seq  = g_sigdiag_idx;
	g_sigdiag[i].cpu  = this_cpu();
	g_sigdiag[i].ev   = (uint32_t)ev;
	g_sigdiag[i].a    = (uint32_t)a;
	g_sigdiag[i].b    = (uint32_t)b;
	g_sigdiag[i].c    = (uint32_t)c;

	/* Throttled live stream: every 512th event goes to the console so a
	 * livelock (hang without abort) shows its repeating event cycle in
	 * the serial log without flooding normal runs.
	 */

	if ((g_sigdiag_idx & (SIGDIAG_N * 8 - 1)) == 0) {
		lowsyslog("<SDT> %u c%u e%u %08x %08x %08x\n",
			  (unsigned)g_sigdiag_idx, (unsigned)g_sigdiag[i].cpu,
			  (unsigned)ev, (unsigned)a, (unsigned)b, (unsigned)c);
	}

	up_irq_restore(flags);
}

/****************************************************************************
 * Name: arm_sigdiag_dump
 *
 * Description:
 *   Dump the ring, oldest entry first.  The ring is snapshotted before
 *   printing: exactly SIGDIAG_N entries are printed, no matter how many
 *   events other CPUs append while the dump is running.  Printing runs
 *   with interrupts disabled on this CPU so the sequence cannot be torn
 *   by a nested abort on the same CPU.
 *
 ****************************************************************************/

void arm_sigdiag_dump(void)
{
	irqstate_t flags = up_irq_save();
	uint32_t n = g_sigdiag_idx;
	uint32_t start = n > SIGDIAG_N ? n - SIGDIAG_N : 0;
	uint32_t i;

	g_sigdiag_dumping = true;

	lowsyslog("<SD> signal delivery ring (n=%u):\n", (unsigned)n);
	for (i = start; i < n; i++) {
		FAR struct sigdiag_entry_s *e = &g_sigdiag[i % SIGDIAG_N];
		lowsyslog("<SD> %02u c%u e%u a=%08x b=%08x c=%08x\n",
			  (unsigned)(e->seq ? e->seq - 1 : 0),
			  (unsigned)e->cpu, (unsigned)e->ev,
			  (unsigned)e->a, (unsigned)e->b, (unsigned)e->c);
	}

	g_sigdiag_dumping = false;
	up_irq_restore(flags);
}
