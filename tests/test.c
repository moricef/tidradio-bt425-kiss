#include "mock.h"
#include "app_att.h"
#include "at.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

my_fifo_t spp_rx_fifo={.size=RX_SIZE,.num=RX_NUM};
static attribute_t *att;
static unsigned route, received, sent, busy, closed, chunks;
static u8 air[2048], wire[2048];

void bls_att_setAttributeTable(u8 *p) { att=(attribute_t*)p; }
void bls_ll_terminateConnection(int reason) { assert(reason==0x13); closed++; }
int blc_gatt_pushHandleValueNotify(int conn, int handle, u8 *p, int n) {
    assert(conn==1 && handle==(int)route && n>0 && n<=20);
    if(busy){ busy--; return 1; }
    assert(received+n<=sizeof air);
    memcpy(air+received,p,n);
    received+=n;
    chunks++;
    return BLE_SUCCESS;
}
void uart_send_dma(unsigned char *p) {
    uart_data_t *block=(uart_data_t*)p;
    assert(!isUartTxDone && sent+block->len<=sizeof wire);
    memcpy(wire+sent,block->data,block->len);
    sent+=block->len;
}
u8 *my_fifo_get(my_fifo_t *f) {
    if(f->rptr==f->wptr) return NULL;
    return f->data[f->rptr%f->num];
}
void my_fifo_pop(my_fifo_t *f) { f->rptr++; }

u8 at_name[NAME_MAX]="K1 KISS";
void at_reset(void) {}
int at_write(void *p) { (void)p; return 0; }
int ota_write(void *p) { (void)p; return 0; }

/* The original firmware's table, from its image: type of each handle, services and their length. */
static void check_layout(void) {
    static const u16 types[]={0,0x2800,0x2803,0x2a00,0x2803,0x2a01,0x2803,0x2a04,0x2800,0x2803,0x2a05,0x2902,
        0x2800,0x2803,0x2a29,0x2803,0x2a24,0x2803,0x2a26, 0x2800,0x2803,0,0, 0x2800,0x2803,0xff01,0x2902,0x2803,0xff02,
        0x2803,0xff21,0x2902,0x2803,0xff22, 0x2800,0x2803,0,0x2901};
    static const u8 starts[][4]={{1,7,0,0x18},{8,4,1,0x18},{12,7,0x0a,0x18},{23,11,0,0xff},{34,4,0x11,0x19}};
    static const u8 decls[][4]={{9,0x20,10,0},{13,2,14,0},{15,2,16,0},{17,2,18,0},{24,0x10,25,0},{27,0x0c,28,0},{29,0x10,30,0},{32,0x0c,33,0},{35,6,36,0}};
    assert(sizeof types/2==38);
    for(unsigned h=1;h<38;h++) if(types[h]) assert(att[h].uuidLen==2 && (att[h].uuid[0]|att[h].uuid[1]<<8)==types[h]);
    for(unsigned i=0;i<5;i++) assert(att[starts[i][0]].attNum==starts[i][1] && !memcmp(att[starts[i][0]].pAttrValue,starts[i]+2,2));
    for(unsigned i=0;i<9;i++) assert(!memcmp(att[decls[i][0]].pAttrValue,decls[i]+1,3));
    assert(att[19].attNum==4 && att[36].uuidLen==16 && att[36].uuid[0]==0x12 && att[36].uuid[1]==0x2b);
    unsigned next=1; while(next<=att[0].attNum) { assert(att[next].uuid[0]==0 && att[next].uuid[1]==0x28 && att[next].attNum); next+=att[next].attNum; }
    assert(next==att[0].attNum+1u);
    puts("PASS services at the same handles as the original firmware");
}

static void reset(unsigned rx) {
    controller_event_handler(HCI_FLAG_EVENT_TLK_MODULE|BLT_EV_FLAG_TERMINATE,0,0);
    assert(!bridge_route());
    controller_event_handler(HCI_FLAG_EVENT_TLK_MODULE|BLT_EV_FLAG_CONNECT,0,0);
    received=sent=busy=closed=chunks=0;
    isUartTxDone=1;
    route=rx;
    att[rx+1].pAttrValue[0]=1;
    assert(bridge_route()==route);
}

/* Like the hardware: the DMA changes slot only when the line goes idle, so an
 * uninterrupted burst fills one slot and the rest is lost. An 80-byte slot was
 * seen to keep 72 bytes. */
static void uart_in(const u8 *p, unsigned n) {
    assert((u8)(spp_rx_fifo.wptr-spp_rx_fifo.rptr)<RX_NUM-1);
    u8 *slot=spp_rx_fifo.data[spp_rx_fifo.wptr++%RX_NUM];
    if(n>RX_SIZE-8) n=RX_SIZE-8;
    slot[0]=(u8)n;
    slot[1]=n>>8;
    memcpy(slot+4,p,n);
}

static void ble_in(const u8 *p, unsigned n, unsigned tx) {
    while(n){
        unsigned amount=n>20 ? 20:n;
        rf_packet_att_write_t packet={.l2capLen=amount+3,.handle=tx};
        memcpy(packet.value,p,amount);
        att[tx].w(&packet);
        p+=amount;
        n-=amount;
    }
}

static void check_channel(unsigned rx) {
    u8 payload[660];
    for(unsigned i=0;i<sizeof payload;i++) payload[i]=(u8)i;
    reset(rx);
    assert(att[rx+1].attrLen==2 && att[rx+3].w);
    assert(att[rx-1].pAttrValue[1]==rx && att[rx+2].pAttrValue[1]==rx+3);
    for(unsigned trial=0;trial<35;trial++){
        received=sent=0;
        uart_in(payload,330);
        uart_in(payload+330,330);
        busy=3;
        ble_in(payload,sizeof payload,rx+3);
        for(unsigned i=0;i<64;i++){
            bridge_poll();
            if(i%2) isUartTxDone=1;
        }
        assert(!closed && received==sizeof payload && sent==sizeof payload);
        assert(!memcmp(payload,air,received) && !memcmp(payload,wire,sent));
    }
}

int main(void) {
    my_att_init();
    assert(att && att[0].attNum==NUS_TX);
    check_layout();
    for(unsigned h=1;h<=NUS_TX;h++) assert(att[h].uuidLen==2 || att[h].uuidLen==16);
    check_channel(KISS_RX);
    check_channel(NUS_RX);
    check_channel(RAW_RX);
    puts("PASS BLE KISS / NUS / FF00 bidirectional 660-byte streams, UART busy, BLE retries, wraparound");
    reset(KISS_RX);
    u8 frame[39];
    assert(fread(frame,1,sizeof frame,stdin)==sizeof frame);
    uart_in(frame,sizeof frame);
    bridge_poll(); bridge_poll();
    assert(received==39 && chunks==2 && !memcmp(frame,air,39));
    puts("PASS N0CALL key 2 replay: 39 bytes in 20 + 19");
    /* Longest frame of the K1: FEND, command, 328 bytes, FEND, sent in one burst. */
    u8 longest[331];
    for(unsigned i=0;i<sizeof longest;i++) longest[i]=(u8)(i%191);
    longest[0]=longest[330]=0xc0;
    for(unsigned n=73;n<=sizeof longest;n+=86){
        reset(KISS_RX);
        uart_in(longest,n-1);
        uart_in(longest+330,1);
        for(int i=0;i<40;i++) bridge_poll();
        assert(!closed && received==n && !memcmp(longest,air,n-1) && air[n-1]==0xc0);
    }
    reset(KISS_RX);
    uart_in(longest,sizeof longest);
    for(int i=0;i<40;i++) bridge_poll();
    assert(!closed && received==sizeof longest && !memcmp(longest,air,received));
    puts("PASS 331-byte KISS frame received in one burst");
    reset(KISS_RX);
    ble_in(frame,39,NUS_TX);
    bridge_poll();
    assert(!sent);
    ble_in(frame,39,KISS_TX);
    reset(KISS_RX);
    bridge_poll();
    assert(!sent);
    for(int i=0;i<30;i++) ble_in(frame,39,KISS_TX);
    bridge_poll();
    assert(closed && !sent);
    reset(KISS_RX);
    bridge_rx_overflow=1;
    bridge_poll();
    assert(closed && !received);
    puts("PASS inactive service, disconnect, congestion in both directions");
}

/* The Linux peripheral uses the same UART input and notification path as
 * the tests. Its simulated UART cannot reach a radio. */
int demo_replay(const u8 *frame, unsigned length, u8 *out) {
    if(!length || length>660) return 0;
    my_att_init();
    reset(KISS_RX);
    uart_in(frame,length);
    for(unsigned i=0;i<64;i++) bridge_poll();
    if(received!=length || closed) return 0;
    memcpy(out, air, received);
    return (int)received;
}
