/* Minimal host substitutes for the Telink SDK interfaces used by this profile. */
#pragma once
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef struct {
    u16 attNum;
    u8 perm, uuidLen;
    u32 attrLen;
    u8 *uuid, *pAttrValue;
    int (*w)(void *);
    int (*r)(void *);
} attribute_t;
typedef struct __attribute__((packed)) {
    u8 type, rf_len;
    u16 l2capLen, chanId;
    u8 opcode;
    u16 handle;
    u8 value[20];
} rf_packet_att_write_t;
typedef struct { u32 len; u8 data[70]; } uart_data_t;
/* RX_SIZE and RX_NUM come from sdk.patch, see run.sh. */
typedef struct { u32 size; u8 num, rptr, wptr; u8 data[RX_NUM][RX_SIZE]; } my_fifo_t;
#define TELINK_SPP_DATA_OTA 0x12,0x2B,0x0d,0x0c,0x0b,0x0a,9,8,7,6,5,4,3,2,1,0
#define UART_CONVERT(x) (x)
#define BLS_CONN_HANDLE 1
#define BLE_SUCCESS 0
#define HCI_FLAG_EVENT_TLK_MODULE (1<<24)
#define BLT_EV_FLAG_CONNECT 3
#define BLT_EV_FLAG_TERMINATE 4
#define HCI_ERR_REMOTE_USER_TERM_CONN 0x13
void bls_att_setAttributeTable(u8 *);
void bls_ll_terminateConnection(int);
int blc_gatt_pushHandleValueNotify(int, int, u8 *, int);
void uart_send_dma(unsigned char *);
u8 *my_fifo_get(my_fifo_t *);
void my_fifo_pop(my_fifo_t *);
int controller_event_handler(u32, u8 *, int);
extern volatile u8 isUartTxDone;
