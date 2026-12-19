#include "rc522.h"
#include "i2c.h"

#ifndef RC522_ADDRESS
#define RC522_ADDRESS 0x28U  /* EA=0 và ADR[2:0]=0. */
#endif

enum {
    COMMAND=1, IRQ=4, ERROR=6, FIFO=9, FIFO_LEVEL=10, CONTROL=12,
    FRAMING=13, MODE=17, TX_CONTROL=20, TX_ASK=21, T_MODE=42,
    T_PRESCALE=43, T_RELOAD_H=44, T_RELOAD_L=45, VERSION=55
};
enum phase {
    PROBE, INIT, RESTART, ANTENNA_ON, IDLE, CLEAR_IRQ, FLUSH, SEND,
    FRAME, TRANSCEIVE, START, WAIT_IRQ, READ_ERROR, READ_LEVEL,
    READ_BITS, READ_FIFO, ANTENNA_OFF
};
enum exchange { REQUEST, ANTICOLLISION, SELECT_CARD };

static enum phase phase;
static enum exchange exchange;
static uint8_t init_index, cascade, tx[9], tx_len, rx_len;
static uint32_t next_ms;
static rc522_uid_t current;
static rc522_result_t result;

static uint16_t crc_a(const uint8_t *data, uint8_t len)
{
    uint16_t crc=0x6363U;
    while (len--) {
        crc ^= *data++;
        for (uint8_t bit=0;bit<8;bit++)
            crc=(crc >> 1) ^ ((crc & 1U) ? 0x8408U : 0U);
    }
    return crc;
}

static void finish(rc522_result_t status)
{
    result=status;
    phase=ANTENNA_OFF;
}

static void anticollision(void)
{
    exchange=ANTICOLLISION;
    tx[0]=(uint8_t)(0x93U + 2U*cascade);
    tx[1]=0x20U;
    tx_len=2;
    phase=IDLE;
}

static void parse(const uint8_t *rx)
{
    if (exchange==REQUEST) {
        anticollision();
    } else if (exchange==ANTICOLLISION) {
        if ((rx[0]^rx[1]^rx[2]^rx[3]) != rx[4]) { finish(RC522_ERROR); return; }
        const uint8_t skip=rx[0]==0x88U ? 1U : 0U;
        if ((cascade==2U && skip) || current.length+4U-skip>sizeof current.bytes) {
            finish(RC522_ERROR);
            return;
        }
        for (uint8_t i=skip;i<4;i++) current.bytes[current.length++]=rx[i];
        tx[1]=0x70U;
        for (uint8_t i=0;i<5;i++) tx[2+i]=rx[i];
        const uint16_t crc=crc_a(tx,7);
        tx[7]=(uint8_t)crc;
        tx[8]=(uint8_t)(crc>>8);
        tx_len=9;
        exchange=SELECT_CARD;
        phase=IDLE;
    } else {
        const uint16_t crc=crc_a(rx,1);
        const bool more=(tx[2]==0x88U);
        if (rx[1]!=(uint8_t)crc || rx[2]!=(uint8_t)(crc>>8) ||
            (((rx[0]&4U)!=0U)!=more)) {
            finish(RC522_ERROR);
        } else if (more) {
            ++cascade;
            anticollision();
        } else {
            finish(RC522_TAG);
        }
    }
}

rc522_result_t rc522_poll(uint32_t now, rc522_uid_t *uid)
{
    // Timer tự chạy khi phát xong, prescaler 169 và reload 1200 cho khoảng 15 ms.
    static const uint8_t config[][2]={
        {COMMAND,0},{MODE,0x3d},{TX_ASK,0x40},{T_MODE,0x80},
        {T_PRESCALE,0xa9},{T_RELOAD_H,4},{T_RELOAD_L,0xb0},{TX_CONTROL,0x80}
    };
    uint8_t value, rx[5];
    bool ok=true;
    const uint8_t short_frame=exchange==REQUEST ? 7U : 0U;
    switch (phase) {
    case PROBE:
        if ((int32_t)(now-next_ms)<0) return RC522_PENDING;
        ok=i2c_read(RC522_ADDRESS,VERSION,&value,1) && value!=0 && value!=0xff;
        init_index=0;
        phase=INIT;
        break;
    case INIT:
        ok=i2c_write(RC522_ADDRESS,config[init_index][0],config[init_index][1]);
        if (++init_index==sizeof config/sizeof config[0]) phase=RESTART;
        break;
    case RESTART:
        if ((int32_t)(now-next_ms)<0) return RC522_PENDING;
        current=(rc522_uid_t){0};
        cascade=0;
        exchange=REQUEST;
        tx[0]=0x26U;
        tx_len=1;
        phase=ANTENNA_ON;
        break;
    case ANTENNA_ON:
        ok=i2c_write(RC522_ADDRESS,TX_CONTROL,0x83);
        phase=IDLE;
        break;
    case IDLE:       ok=i2c_write(RC522_ADDRESS,COMMAND,0); phase=CLEAR_IRQ; break;
    case CLEAR_IRQ:  ok=i2c_write(RC522_ADDRESS,IRQ,0x7f); phase=FLUSH; break;
    case FLUSH:      ok=i2c_write(RC522_ADDRESS,FIFO_LEVEL,0x80); phase=SEND; break;
    case SEND:       ok=i2c_write_register_bytes(RC522_ADDRESS,FIFO,tx,tx_len); phase=FRAME; break;
    case FRAME:      ok=i2c_write(RC522_ADDRESS,FRAMING,short_frame); phase=TRANSCEIVE; break;
    case TRANSCEIVE: ok=i2c_write(RC522_ADDRESS,COMMAND,0x0c); phase=START; break;
    case START:
        ok=i2c_write(RC522_ADDRESS,FRAMING,0x80U|short_frame);
        next_ms=now+40U;
        phase=WAIT_IRQ;
        break;
    case WAIT_IRQ:
        ok=i2c_read(RC522_ADDRESS,IRQ,&value,1);
        if (ok) {
            if (value&0x22U) phase=READ_ERROR;
            else if (value&1U) finish(exchange==REQUEST ? RC522_EMPTY : RC522_ERROR);
            else if ((value&0x10U) || (int32_t)(now-next_ms)>=0) finish(RC522_ERROR);
        }
        break;
    case READ_ERROR:
        ok=i2c_read(RC522_ADDRESS,ERROR,&value,1);
        if (ok && value) finish(RC522_ERROR);
        else phase=READ_LEVEL;
        break;
    case READ_LEVEL:
        ok=i2c_read(RC522_ADDRESS,FIFO_LEVEL,&rx_len,1);
        if (ok && rx_len!=(exchange==REQUEST ? 2U : exchange==ANTICOLLISION ? 5U : 3U))
            finish(RC522_ERROR);
        else phase=READ_BITS;
        break;
    case READ_BITS:
        ok=i2c_read(RC522_ADDRESS,CONTROL,&value,1);
        if (ok && (value&7U)) finish(RC522_ERROR);
        else phase=READ_FIFO;
        break;
    case READ_FIFO:
        ok=i2c_read(RC522_ADDRESS,FIFO,rx,rx_len);
        if (ok) parse(rx);
        break;
    case ANTENNA_OFF:
        ok=i2c_write(RC522_ADDRESS,TX_CONTROL,0x80);
        if (ok) {
            next_ms=now+100U; /* Tắt trường RF giữa hai lần đọc. */
            phase=RESTART;
            if (result==RC522_TAG) *uid=current;
            return result;
        }
        break;
    }
    if (ok) return RC522_PENDING;
    phase=PROBE;
    next_ms=now+1000U;
    return RC522_ERROR;
}
