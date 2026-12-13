#include "fd_uart.h"
#include <string.h>
#define RX_SIZE 1024u
#define TX_SIZE 4096u
typedef struct {
    UART_HandleTypeDef *hal;
    uint8_t rx[RX_SIZE], tx[TX_SIZE], byte;
    volatile uint16_t rh, rt, th, tt, inflight;
    volatile bool recover;
    FdUartStats stats;
} Port;
static Port ports[2];
void FdUart_Init(UART_HandleTypeDef *z, UART_HandleTypeDef *m) {
    memset(ports, 0, sizeof(ports));
    ports[0].hal = z;
    ports[1].hal = m;
    for (unsigned i = 0; i < 2; ++i)
        if (HAL_UART_Receive_IT(ports[i].hal, &ports[i].byte, 1) != HAL_OK)
            ports[i].recover = true;
}
bool FdUart_Read(FdUartId id, uint8_t *b) {
    Port *p = &ports[id];
    if (p->rt == p->rh)
        return false;
    *b = p->rx[p->rt];
    p->rt = (p->rt + 1u) % RX_SIZE;
    return true;
}
bool FdUart_Write(FdUartId id, const void *data, size_t n) {
    Port *p = &ports[id];
    const uint8_t *d = data;
    if (!d || n > TX_SIZE - 1u || n > (TX_SIZE + p->tt - p->th - 1u) % TX_SIZE)
        return false;
    uint16_t head = p->th;
    for (size_t i = 0; i < n; ++i) {
        p->tx[head] = d[i];
        head = (head + 1u) % TX_SIZE;
    }
    __DMB();
    p->th = head;
    return true;
}
bool FdUart_Idle(FdUartId id) {
    return ports[id].th == ports[id].tt && !ports[id].inflight;
}
const FdUartStats *FdUart_Stats(FdUartId id) {
    return &ports[id].stats;
}
void FdUart_Task(void) {
    for (unsigned i = 0; i < 2; ++i) {
        Port *p = &ports[i];
        if (p->recover) {
            p->recover = false;
            (void)HAL_UART_AbortReceive(p->hal);
            __HAL_UART_CLEAR_OREFLAG(p->hal);
            if (HAL_UART_Receive_IT(p->hal, &p->byte, 1) != HAL_OK)
                p->recover = true;
        }
        if (!p->inflight && p->tt != p->th) {
            uint16_t n = p->th > p->tt ? (unsigned)(p->th - p->tt) : TX_SIZE - p->tt;
            p->inflight = n;
            if (HAL_UART_Transmit_IT(p->hal, &p->tx[p->tt], n) != HAL_OK) {
                p->inflight = 0;
                ++p->stats.tx_error;
            }
        }
    }
}
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) {
    for (unsigned i = 0; i < 2; ++i) {
        Port *p = &ports[i];
        if (p->hal != h)
            continue;
        uint16_t next = (p->rh + 1u) % RX_SIZE;
        if (next == p->rt)
            ++p->stats.rx_overflow;
        else {
            p->rx[p->rh] = p->byte;
            __DMB();
            p->rh = next;
        }
        if (HAL_UART_Receive_IT(h, &p->byte, 1) != HAL_OK)
            p->recover = true;
        break;
    }
}
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) {
    for (unsigned i = 0; i < 2; ++i)
        if (ports[i].hal == h) {
            ports[i].tt = (ports[i].tt + ports[i].inflight) % TX_SIZE;
            ports[i].inflight = 0;
            break;
        }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h) {
    for (unsigned i = 0; i < 2; ++i)
        if (ports[i].hal == h) {
            ++ports[i].stats.uart_error;
            ports[i].recover = true;
            break;
        }
}
