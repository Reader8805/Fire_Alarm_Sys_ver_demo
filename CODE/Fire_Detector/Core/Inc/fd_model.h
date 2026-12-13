/** @file fd_model.h @brief Domain thuan C, khong phu thuoc HAL/ISR. */
#ifndef FD_MODEL_H
#define FD_MODEL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "app_config.h"
typedef enum { FD_SMOKE = 1, FD_BUTTON = 2, FD_SOUNDER = 3 } FdKind;
typedef enum { FD_OK = 0, FD_LOW_BAT = 1, FD_ERROR = 2 } FdStatus;
typedef enum {
    FD_REGISTERED = 1,
    FD_FIRE_ON,
    FD_FIRE_OFF,
    FD_FAULT_ON,
    FD_FAULT_OFF,
    FD_ADDRESS,
    FD_LEFT,
    FD_ACK_FIRE,
    FD_ACK_FAULT
} FdEvent;
typedef struct {
    uint8_t mac[8];
    uint8_t id, kind;
    uint16_t address;
} FdRegistration;
typedef struct {
    FdRegistration reg;
    uint32_t last_seen;
    uint8_t status, temperature;
    bool seen, address_valid, offline, fire;
    uint8_t endpoint;
} FdNode;
typedef struct {
    uint32_t time;
    uint8_t id, event, status, temperature;
} FdLog;
typedef struct {
    FdRegistration registrations[APP_NODE_COUNT];
    FdLog logs[APP_LOG_COUNT];
    uint16_t log_head, log_count;
} FdSnapshot;
typedef struct {
    FdNode nodes[APP_NODE_COUNT];
    FdSnapshot saved;
    uint32_t boot_ms;
    bool fire, fault, fire_muted, fault_muted, dirty;
    uint32_t rejected;
} FdModel;
/** @param m [out] context. @param saved [in] nullable validated snapshot.
 * @param now [in] uptime ms. Boot grace applies to restored devices. */
void FD_Init(FdModel *m, const FdSnapshot *saved, uint32_t now);
/** [in/out] m; [in] MAC, short address, id 1..30, kind 1..3, timestamp.
 * @return false if ID/MAC conflict or invalid input; never overwrites another device. */
bool FD_Register(FdModel *m, const uint8_t mac[8], uint16_t address, uint8_t id, uint8_t kind,
                 uint32_t now, uint32_t stamp);
/** [in] MAC/address notification; [out] update matching registered node only. */
bool FD_Address(FdModel *m, const uint8_t mac[8], uint16_t address, uint32_t stamp);
/** [in] active leave notification. Registration is retained, node becomes faulty. */
void FD_Leave(FdModel *m, const uint8_t mac[8], uint32_t stamp);
/** [in] source address/endpoint and exactly 4 application bytes.
 * @return accepted only when source belongs to the claimed registered ID. */
bool FD_Report(FdModel *m, uint16_t source, uint8_t endpoint, const uint8_t data[4], uint32_t now,
               uint32_t stamp);
/** [in] now ms, timestamp. [out] timeouts, aggregate alarms and transition log. */
void FD_Tick(FdModel *m, uint32_t now, uint32_t stamp);
/** [in] fire=true acknowledges fire output, false acknowledges fault output.
 * New fault/fire on ANY device rearms that output; normal reports cannot clear others. */
void FD_Acknowledge(FdModel *m, bool fire, uint32_t stamp);
/** [in] registered ID. [out] 4-byte coordinator reply: ID, system alarm, 0, 0. */
void FD_Reply(const FdModel *m, uint8_t id, uint8_t out[4]);
/** [out] telemetry JSON for registered slots only. @return bytes, or 0 on no space. */
size_t FD_Telemetry(const FdModel *m, char *out, size_t capacity);
/** [in] page 0..5. [out] <=5 registered nodes + 4 system keys.
 * Page 0 always sends system keys; empty later pages return 0. */
size_t FD_TelemetryPage(const FdModel *m, unsigned page, char *out, size_t capacity);
/** [in] timestamp either Unix seconds, or uptime seconds with bit31 set. */
void FD_Log(FdModel *m, uint8_t id, FdEvent event, uint32_t stamp);
#endif
