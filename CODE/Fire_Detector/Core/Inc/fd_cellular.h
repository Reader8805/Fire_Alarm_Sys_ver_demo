#ifndef FD_CELLULAR_H
#define FD_CELLULAR_H
#include "fd_model.h"
typedef struct {
    bool registered, mqtt_connected, configured;
    uint32_t failures, sms_sent, published, line_overflow;
    uint8_t phase;
} CellDiagnostics;
/** [in] uptime. [out] start nonblocking modem init; UART transport initialized first. */
void Cell_Init(uint32_t now);
/** [in] uptime and immutable model. [out] advance AT, SMS and MQTT transactions.
 * Never waits for network in a loop, never runs in interrupt context. */
void Cell_Task(uint32_t now, const FdModel *model);
/** [in] fault device ID 1..30. [out] coalescing pending SMS bitmask. */
void Cell_QueueFault(uint8_t id);
/** [out] request latest telemetry snapshot. Coalesces repeated requests. */
void Cell_RequestTelemetry(void);
const CellDiagnostics *Cell_Diagnostics(void);
#endif
