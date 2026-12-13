/** @file fd_uart.h @brief UART interrupt transport, mot producer/mot consumer. */
#ifndef FD_UART_H
#define FD_UART_H
#include "main.h"
#include <stdbool.h>
#include <stddef.h>
typedef enum { FD_UART_ZIGBEE = 0, FD_UART_MODEM = 1 } FdUartId;
typedef struct {
    volatile uint32_t rx_overflow, uart_error, tx_error;
} FdUartStats;
/** [in] initialized HAL handles. [out] start RX interrupts, clear queues. */
void FdUart_Init(UART_HandleTypeDef *zigbee, UART_HandleTypeDef *modem);
/** [in] ID. [out] byte. @return false if empty. Main context only. */
bool FdUart_Read(FdUartId id, uint8_t *byte);
/** [in] bytes copied into queue. @return false if queue full; no partial enqueue. */
bool FdUart_Write(FdUartId id, const void *bytes, size_t size);
/** [in] ID. @return true only after software queue AND HAL TX have drained. */
bool FdUart_Idle(FdUartId id);
/** [out] service TX and recover failed RX; call every main-loop iteration. */
void FdUart_Task(void);
const FdUartStats *FdUart_Stats(FdUartId id);
#endif
