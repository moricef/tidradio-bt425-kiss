/* AT commands on FF22 (answers on FF21), as on the original firmware, and saved settings. */
#pragma once
#define NAME_MAX 18
#define KIT_VERSION "1.8"
#define KIT_VERSION_BYTES 'K','I','S','S',' ','1','.','8'
extern unsigned char at_name[NAME_MAX], at_scan[NAME_MAX + 2];
void at_load(void);
void at_reset(void);
void at_poll(void);
int at_busy(void);
unsigned int at_auto_off(void); /* minutes without a connection before switching off, 0 = never */
void at_paint_stack(void);
int at_write(void *packet);
extern unsigned char ota_kept; /* the original firmware is still in the update slot: no update */
void ota_prepare(void);
unsigned int ota_window(void); /* seconds left to start an update */
unsigned int at_baud(void);
unsigned char at_power(void);
