/* gcc -DPOWER_TEST test_power.c -o /tmp/t && /tmp/t */
#include <assert.h>
#include <stdio.h>
#include "power.c"
u32 now_us; int button, led, slept, writes, linked, mask; volatile u8 isUartTxDone = 1;
int at_busy(void) { return 0; }
u8 at_power(void) { return 0; }
u8 ota_kept, bridge_active;
static u32 minutes = 60;
u32 at_auto_off(void) { return minutes; }
static void run(u32 ms);
static int edges, high;
static void watch(int ms) { edges = high = 0; while (ms--) { int was = led; run(1); edges += led != was; high += led; } }
void at_poll(void) {}
void at_paint_stack(void) {}
static void run(u32 ms) { while (ms--) { now_us += 1000; power_poll(); } }
static void boot(u32 t) {
	now_us = t; button = 1; slept = writes = 0;
	down = 1; armed = stopping = window = updating = active = bridge_active = 0; idle = 0;
	power_init(); run(500); button = 0; run(100);
}
static int try_ota(void) { int n = writes; ota_write(0); return writes > n; }
int main(void) {
	/* second start: the 32-bit timer wraps during the scenario */
	u32 starts[] = {0, 0xffffffffu - 2000000u};
	for (int i = 0; i < 2; i++) {
		boot(starts[i]); assert(!slept && !try_ota());        /* waking press */
		button = 1; run(200); assert(!slept); button = 0; run(700); assert(slept && !led); /* short press */
		boot(starts[i]); button = 1; run(10); button = 0; run(700); assert(!slept);        /* bounce */
		boot(starts[i]); button = 1; run(3200); assert(try_ota() && ota_window());
		ota_kept = 1; assert(!try_ota()); ota_kept = 0; button = 0; run(3000);
		assert(!slept && try_ota()); watch(10000); assert(edges >= 38 && edges <= 42 && high > 2000 && high < 2800); /* double flash */
		run(110000); assert(!try_ota() && !slept);             /* window closes */
		boot(starts[i]); button = 1; run(3200); button = 0; run(100); ota_started();
		run(130000); assert(try_ota()); button = 1; run(200); button = 0; run(900); assert(!slept); /* update protected */
		ota_ended(); assert(!try_ota());
		button = 1; run(200); button = 0; run(700); assert(slept);
		boot(starts[i]); button = 1; run(3200); button = 0; run(100);
		button = 1; run(200); button = 0; run(700); assert(slept && !try_ota()); /* off during window */
	}
	boot(0); assert(mask == SUSPEND_ADV);                                 /* sleep only when idle */
	linked = 1; run(10); assert(mask == SUSPEND_DISABLE); linked = 0; run(10); assert(mask == SUSPEND_ADV);
	isUartTxDone = 0; run(1); assert(mask == SUSPEND_DISABLE); isUartTxDone = 1; run(1); assert(mask == SUSPEND_ADV);
	button = 1; run(1); assert(mask == SUSPEND_DISABLE); run(3200); button = 0; run(100);
	assert(mask == SUSPEND_DISABLE); run(121000); assert(mask == SUSPEND_ADV);
	boot(0); watch(20000); assert(edges >= 19 && edges <= 21 && high > 1000 && high < 1500); /* nothing connected */
	linked = 1; run(5); watch(5000); assert(!edges && high == 5000);                       /* connected */
	edges = 0; for (int k = 0; k < 20; k++) { int e = edges; bridge_active = 1; watch(100); edges += e; } assert(edges >= 30);
	run(400); watch(3000); assert(!edges && high == 3000); linked = 0;                     /* solid again */
	for (int i = 0; i < 2; i++) {                                                          /* auto-off */
		minutes = 10; boot(starts[i]); run(595000); assert(!slept); run(7000); assert(slept && !led);
		boot(starts[i]); run(500000); linked = 1; run(1300000); assert(!slept);        /* connected, no traffic */
		linked = 0; run(595000); assert(!slept); run(7000); assert(slept);             /* counts again from there */
		boot(starts[i]); run(590000); button = 1; run(3200); button = 0; run(100); ota_started(); run(700000);
		assert(!slept); ota_ended(); run(595000); assert(!slept); run(7000); assert(slept);
		minutes = 120; boot(starts[i]); run(7190000); assert(!slept); run(12000); assert(slept);
		minutes = 0; boot(starts[i]); run(8000000); assert(!slept);
	}
	puts("PASS button: wake, short press, bounce, update window, timeout, protection, timer wrap, sleep, LED, auto-off");
}
