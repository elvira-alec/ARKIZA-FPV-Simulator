/* In-memory serial ports replacing drivers/serial_tcp.c: no sockets, no threads. GPL-3.0-or-later. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "common/utils.h"
#include "drivers/serial.h"
#include "drivers/serial_tcp.h"

static tcpPort_t ports[SERIAL_PORT_COUNT];
static const struct serialPortVTable vt;
bool tcpIsStart(void) { return true; }
serialPort_t *serTcpOpen(int id, serialReceiveCallbackPtr cb, void *cbd, uint32_t baud, portMode_e mode, portOptions_e opt)
{
    if (id < 0 || id >= SERIAL_PORT_COUNT) return NULL;
    tcpPort_t *s = &ports[id];
    memset(&s->port, 0, sizeof s->port);
    s->port.vTable = &vt;
    s->port.rxBufferSize = RX_BUFFER_SIZE;
    s->port.txBufferSize = TX_BUFFER_SIZE;
    s->port.rxBuffer = s->rxBuffer;
    s->port.txBuffer = s->txBuffer;
    s->port.rxCallback = cb;
    s->port.rxCallbackData = cbd;
    s->port.mode = mode;
    s->port.baudRate = baud;
    s->port.options = opt;
    return &s->port;
}
void tcpDataIn(tcpPort_t *s, uint8_t *ch, int n)
{
    while (n--) { s->port.rxBuffer[s->port.rxBufferHead] = *ch++; s->port.rxBufferHead = (s->port.rxBufferHead + 1) % s->port.rxBufferSize; }
}
void tcpDataOut(tcpPort_t *s) { UNUSED(s); }
static uint32_t rxWaiting(const serialPort_t *p) { return (p->rxBufferHead + p->rxBufferSize - p->rxBufferTail) % p->rxBufferSize; }
static uint32_t txFree(const serialPort_t *p) { return p->txBufferSize - 1; }
static uint8_t rd(serialPort_t *p) { uint8_t c = p->rxBuffer[p->rxBufferTail]; p->rxBufferTail = (p->rxBufferTail + 1) % p->rxBufferSize; return c; }
static void wr(serialPort_t *p, uint8_t c) { UNUSED(p); static int on = -1; if (on < 0) on = getenv("BFL_CLI_ECHO") != NULL; if (on) fputc(c, stderr); }
static bool txEmpty(const serialPort_t *p) { UNUSED(p); return true; }
static const struct serialPortVTable vt = {
    .serialWrite = wr, .serialTotalRxWaiting = rxWaiting, .serialTotalTxFree = txFree,
    .serialRead = rd, .isSerialTransmitBufferEmpty = txEmpty,
};
