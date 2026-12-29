/* gcc -DPOWER_TEST -DKIT_OTA -I../telink test_at.c -o /tmp/t && /tmp/t */
#include <assert.h>
#include <stdio.h>
#include "at.c"
u32 now_us; u8 flash[0x20000]; int reboots, erases, cleared; u32 ota_program_offset;
u32 ota_window(void) { return 7; }
static u8 sent[ORIGINAL * 2]; static u32 total;
static int enabled = 1, busy; static char got[256]; static int len;
int at_enabled(void) { return enabled; }
int blc_gatt_pushHandleValueNotify(int c, int h, u8 *p, int n) {
	assert(c == 1 && h == AT_RX && n > 0 && n <= 20);
	if (busy) { busy--; return 1; }
	if (total + n <= sizeof sent) memcpy(sent + total, p, n);
	total += n;
	if (len + n < (int)sizeof got) { memcpy(got + len, p, n); len += n; got[len] = 0; }
	return 0;
}
static const char *at(const char *cmd) {
	int n = strlen(cmd); len = 0; got[0] = 0;
	for (int i = 0; i < n; i += 20) {
		rf_packet_att_write_t p = {.l2capLen = 3 + (n - i > 20 ? 20 : n - i)};
		memcpy(p.value, cmd + i, p.l2capLen - 3); at_write(&p);
	}
	for (int i = 0; i < 20; i++) { now_us += 1000; at_poll(); }
	return got;
}
static void restart(void) { at_reset(); resetting = reboots = 0; at_load(); }
#define IS(cmd, want) assert(!strcmp(at(cmd), want))
#define OK "\r\nOK\r\n"
#define ERR "\r\nERROR\r\n"
int main(void) {
	memset(flash, 255, sizeof flash);
	memcpy(flash + 0x1F000, "\x66\x55\x44\x33\x22\x11", 6);
	restart();
	assert(at_baud() == 38400 && at_power() == 182 && !memcmp(at_scan, "\x08\x09K1 KISS", 9));
	IS("AT\r\n", OK); IS("AT+GMR\r\n", "\r\n+VERSION: K1 KISS 1.8\r\n" OK);
	IS("AT+BAUD?\r\n", "\r\n+BAUD: 38400bps\r\n" OK); IS("AT+NAME?\r\n", "\r\n+NAME: K1 KISS\r\n" OK);
	IS("AT+LBDADDR?\r\n", "\r\n+LBDADDR: 112233445566\r\n" OK); IS("AT+RFPW?\r\n", "\r\n+RFPW: 24\r\n" OK);
	at_paint_stack(); stack_area[200] = 0; IS("AT+STACK?\r\n", "\r\n+STACK: 200\r\n" OK);
	const char *bad[] = {"X\r\n", "AT+BAUD=\r\n", "AT+BAUD=10\r\n", "AT+BAUD=5x\r\n", "AT+BAUD=99999999999\r\n", "AT+RFPW=40\r\n",
		"AT+NAME=\r\n", "AT+NAME=1234567890123456789\r\n", "AT+NAME=\xc3\xa9\r\n", "AT+OTAEN=1\r\n", "AT+RSTX\r\n",
		"AT+NAME=1234567890123456789012345678901234567890123456789\r\n"};
	for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) IS(bad[i], ERR);
	assert(!erases);
	IS("AT+BAUD=2\r\n", OK); assert(at_baud() == 38400); IS("AT+NAME=123456789012345678\r\n", OK); IS("AT+RFPW=0\r\n", OK);
	busy = 3; IS("AT+RST\r\n", OK); assert(!reboots && at_busy()); now_us += 500000; at_poll(); assert(reboots);
	restart(); assert(at_baud() == 9600 && at_power() == 63 && at_scan[0] == 19 && !memcmp(at_name, "123456789012345678", 18));
	flash[SETTINGS + 5] ^= 1; restart(); assert(at_baud() == 38400 && at_scan[0] == 8); /* damaged settings */
	IS("AT+BAUD=7\r\n", OK); restart(); assert(at_baud() == 115200);
	IS("AT+RESTORE\r\n", OK); restart(); assert(at_baud() == 38400);
	IS("AT+AUTOOFF?\r\n", "\r\n+AUTOOFF: 60\r\n" OK);
	const u32 allowed[] = {0, 10, 30, 60, 120};
	for (int i = 0; i < 5; i++) { char c[32]; sprintf(c, "AT+AUTOOFF=%u\r\n", allowed[i]); IS(c, OK); assert(at_auto_off() == allowed[i]); restart(); assert(at_auto_off() == allowed[i] && at_baud() == 38400); }
	IS("AT+AUTOOFF=5\r\n", ERR); IS("AT+AUTOOFF=\r\n", ERR); IS("AT+AUTOOFF=130\r\n", ERR); assert(at_auto_off() == 120);
	{ /* settings saved by 1.5: baud and power in whole bytes */
		u8 old[28] = {0x4b, 0x31, 0x53, 0x31, 7, 10, 'O', 'L', 'D'}; u32 sum = 0x5A5A;
		for (int i = 0; i < 24; i++) sum = sum * 31 + old[i];
		memcpy(old + 24, &sum, 4); memcpy(flash + SETTINGS, old, 28); restart();
		assert(at_baud() == 115200 && at_auto_off() == 60 && !memcmp(at_name, "OLD", 4));
	}
	IS("AT+RESTORE\r\n", OK); restart(); assert(at_auto_off() == 60);
	enabled = 0; IS("AT\r\n", ""); assert(!at_busy()); enabled = 1; IS("AT\r\n", OK);
	at("AT+BA"); at_reset(); IS("AT\r\n", OK); /* disconnected in the middle of a line */
	for (u32 i = 0; i < 0x20000; i++) assert(flash[i] == 255 || (i >= SETTINGS && i < SETTINGS + 40) || (i >= 0x1F000 && i < 0x1F006));
	/* the original firmware left in the other slot by an installation */
	for (ota_program_offset = 0; ota_program_offset <= 0x10000; ota_program_offset += 0x10000) {
		u8 *slot = flash + ota_program_offset;
		restart(); cleared = 0; ota_prepare(); assert(!ota_kept && cleared == 1);
		IS("AT+OTA?\r\n", "\r\n+OTA: 7,0\r\n" OK); IS("AT+DUMP\r\n", ERR); IS("AT+FREE\r\n", ERR);
		for (u32 i = 0; i < ORIGINAL; i++) slot[i] = i * 7 + (i >> 8);
		memset(slot + 8, 0, 4) /* as ota_set_flag() does */; memcpy(slot + 24, "\xab\xab\0\0", 4);
		ota_prepare(); assert(!ota_kept && cleared == 2);            /* another size: ours */
		memcpy(slot + 24, "\xd4\xee\0\0", 4);
		ota_prepare(); assert(ota_kept && cleared == 2);
		IS("AT+OTA?\r\n", "\r\n+OTA: 7,1\r\n" OK);
		memcpy(slot + 8, "KNLT", 4); ota_prepare(); assert(!ota_kept && cleared == 3); cleared = 2; /* never retired */
		memset(slot + 8, 0, 4); ota_prepare(); assert(ota_kept);
		const char head[] = "\r\n+DUMP: 61140\r\n" OK;
		total = 0; at("AT+DUMP\r\n"); assert(at_busy());
		for (int i = 0; i < 9000 && at_busy(); i++) { busy = i % 3 == 0; at_poll(); }
		busy = 0; assert(!at_busy() && total == (ORIGINAL + 15) / 16 * 18 + strlen(head));
		assert(!memcmp(sent, head, strlen(head)));
		for (u32 i = 0; i < (ORIGINAL + 15) / 16; i++) {
			u8 *b = sent + strlen(head) + 18 * i;
			assert((b[0] | b[1] << 8) == (int)i && !memcmp(b + 2, slot + 16 * i, 16));
		}
		IS("AT\r\n", OK);
		at("AT+DUMP\r\n"); at_reset(); assert(!at_busy()); IS("AT\r\n", OK);   /* disconnected */
		erases = 0; IS("AT+FREE\r\n", OK); assert(erases == 1 && resetting && slot[0] == 255);
		restart(); ota_prepare(); assert(!ota_kept && cleared == 3);
		memset(slot, 255, 0xF000);
	}
	puts("PASS AT: answers, errors, saved settings, damaged settings, restart, congestion, disconnect, original kept");
}
