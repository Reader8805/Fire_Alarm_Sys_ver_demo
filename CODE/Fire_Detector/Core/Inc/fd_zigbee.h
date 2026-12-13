#ifndef FD_ZIGBEE_H
#define FD_ZIGBEE_H
#include "fd_protocol.h"
typedef enum { ZB_BOOT, ZB_CONFIGURING, ZB_READY, ZB_FAULT } ZbState;
typedef struct {
    ZbState state;
    uint32_t timeouts, rejected, tx_failures, frames;
    uint8_t last_error;
    bool status_valid;
    uint8_t actual_network, actual_type, actual_channel;
    uint16_t actual_pan;
    uint8_t last_type, last_code, pending_code, config_step;
    uint16_t last_size;
    uint8_t last_frame[48]; /* Watch in debugger: last verified UART frame. */
    bool config_mismatch, joining;
    E18Parser parser;
} ZbDiagnostics;
/** [in] uptime ms. [out] start coordinator state machine; UART initialized first. */
void ZB_Init(uint32_t now);
/** [in] uptime ms. [out] parse RX, advance configuration and command timeouts. */
void ZB_Task(uint32_t now);
/** [in] permit join. @return queued, false if not ready. */
bool ZB_PermitJoin(bool open);
/** [in] unicast address, endpoint, 4 bytes. @return queued, not delivery confirmation. */
bool ZB_Send(uint16_t address, uint8_t endpoint, const uint8_t data[4]);
/** [in] MAC. @return queued ZDO address query; result via ZB_OnFrame. */
bool ZB_Resolve(const uint8_t mac[8]);
/** Explicit maintenance request: queue a fresh status query, then reconfigure only if needed.
 * [out] false if configuration already runs; otherwise request accepted asynchronously.
 * A correct existing network is retained; rebuilding a mismatched network requires leaf rejoin. */
bool ZB_Reconfigure(void);
const ZbDiagnostics *ZB_Diagnostics(void);
/** Application callback in main context. [in] checksum-validated immutable frame. */
void ZB_OnFrame(const uint8_t *frame, size_t size, uint32_t now);
#endif
