#include "fd_zigbee.h"
#include "fd_uart.h"
#include "app_config.h"
#include <string.h>
static ZbDiagnostics diag;
static uint32_t due, sent_at, health_at, join_at, formation_deadline;
static bool forming, maintenance_requested;
static uint8_t step, pending_code, sequence;
static uint16_t old_pan;
static uint8_t old_channel;
static bool pending;
static int join_request;
static uint8_t wire[257];
static bool command(uint8_t type, uint8_t code, const uint8_t *data, size_t n) {
    size_t size = E18_Encode(type, code, data, n, wire, sizeof(wire));
    return size && FdUart_Write(FD_UART_ZIGBEE, wire, size);
}
static void fault(uint8_t code) {
    diag.state = ZB_FAULT;
    diag.last_error = code;
    pending = false;
    due = HAL_GetTick() + 5000u;
}
void ZB_Init(uint32_t now) {
    memset(&diag, 0, sizeof(diag));
    step = 0;
    forming = false;
    maintenance_requested = false;
    pending = false;
    join_request = -1;
    diag.state = ZB_BOOT;
    due = now + 1000u;
}
const ZbDiagnostics *ZB_Diagnostics(void) {
    return &diag;
}
static bool status_matches(const uint8_t *f, size_t n) {
    return n >= 19 && f[4] == 0 && f[5] == 0 && f[14] == APP_CHANNEL &&
           FD_LE16(f + 15) == APP_PAN_ID;
}
static void receive(const uint8_t *f, size_t n, uint32_t now) {
    ++diag.frames;
    diag.last_type = f[2];
    diag.last_code = f[3];
    diag.last_size = (uint16_t)n;
    memcpy(diag.last_frame, f, n < sizeof(diag.last_frame) ? n : sizeof(diag.last_frame));
    if (f[2] == 0 && pending && f[3] == pending_code) {
        pending = false;
        if (pending_code == 0) {
            if (n >= 19) {
                diag.status_valid = true;
                diag.actual_network = f[4];
                diag.actual_type = f[5];
                diag.actual_channel = f[14];
                diag.actual_pan = FD_LE16(f + 15);
            }
            if (n < 7) {
                fault(0xE1);
                return;
            }
            if (status_matches(f, n)) {
                bool initial = diag.state != ZB_READY;
                diag.state = ZB_READY;
                health_at = now;
                step = 0;
                diag.config_mismatch = false;
                diag.last_error = 0;
                forming = false;
                maintenance_requested = false;
                if (initial)
                    join_request = 0;
            } else if (f[4] == 0) {
                if (n >= 19) {
                    old_pan = FD_LE16(f + 15);
                    old_channel = f[14];
                }
                if (maintenance_requested) {
                    maintenance_requested = false;
                    diag.config_mismatch = false;
                    diag.state = ZB_CONFIGURING;
                    step = 0;
                    due = now;
                } else {
                    diag.config_mismatch = true;
                    fault(0xE2);
                }
            } else if (forming) {
                if ((int32_t)(now - formation_deadline) >= 0)
                    fault(0xE4);
                else {
                    diag.state = ZB_BOOT;
                    due = now + 500u;
                }
            } else {
                maintenance_requested = false;
                diag.state = ZB_CONFIGURING;
                step = 1;
                due = now;
            }
        } else if (n < 6 || f[4] != 0)
            fault(n >= 6 ? f[4] : 0xE3);
        else if (diag.state == ZB_CONFIGURING) {
            ++step;
            if (step == 1)
                due = now + 1000u; /* Let leave-network operation settle before RESET. */
            if (step == 2)
                due = now + 1500u; /* reset ACK: wait for boot before setters */
            if (step == 7) {
                step = 0;
                diag.state = ZB_BOOT;
                forming = true;
                formation_deadline = now + 15000u;
                due = now + 1000u;
            }
        } else if (pending_code == 2 || pending_code == 3) {
            diag.joining = pending_code == 2;
            join_at = now;
        }
    }
    if (f[2] == 0x80 && f[3] == 2 && n >= 6) {
        diag.joining = f[4] != 0;
        join_at = now;
    }
    if (f[2] == 0x80 && f[3] == 0) {
        if (diag.state == ZB_CONFIGURING && (step == 1 || step == 2)) {
            /* Some E18 firmware reports boot without returning reset ACK. */
            step = 2;
            due = now + 1000u;
        } else {
            diag.state = ZB_BOOT;
            due = now + 1000u;
        }
        pending = false;
    }
    if (f[2] == 0x02 && f[3] == 0x0F && n >= 7 && f[4] != 0)
        ++diag.tx_failures;
    if (f[2] == 0x8F && f[3] == 0x02 && n >= 12 && f[10] != 0)
        ++diag.tx_failures;
    ZB_OnFrame(f, n, now);
}
void ZB_Task(uint32_t now) {
    static uint32_t overflow;
    uint32_t lost = FdUart_Stats(FD_UART_ZIGBEE)->rx_overflow;
    if (lost != overflow) {
        diag.parser.used = 0;
        overflow = lost;
        ++diag.rejected;
    }
    uint8_t b;
    unsigned budget = 512;
    while (budget-- && FdUart_Read(FD_UART_ZIGBEE, &b))
        if (E18_Parse(&diag.parser, b, now))
            receive(diag.parser.bytes, diag.parser.expected, now);
    if (diag.joining && (uint32_t)(now - join_at) >= APP_JOIN_MS)
        diag.joining = false;
    if (pending) {
        if ((uint32_t)(now - sent_at) > 2000u) {
            ++diag.timeouts;
            fault(0xE0);
        }
        return;
    }
    if (maintenance_requested) {
        /* Explicit action: refresh status before using PAN/channel to leave a network. */
        diag.state = ZB_BOOT;
        diag.config_mismatch = false;
        forming = false;
        due = now;
    }
    if (diag.state == ZB_FAULT) {
        if (diag.config_mismatch || (int32_t)(now - due) < 0)
            return;
        diag.state = ZB_BOOT;
    }
    if ((int32_t)(now - due) < 0)
        return;
    uint8_t code = 0, data[4];
    size_t n = 0;
    bool send = false;
    if (diag.state == ZB_BOOT)
        send = true;
    else if (diag.state == ZB_CONFIGURING) {
        send = true;
        switch (step) {
        case 0: /* Explicitly leave an existing mismatched network. */
            code = 4;
            data[0] = 1;
            data[1] = (uint8_t)old_pan;
            data[2] = (uint8_t)(old_pan >> 8);
            data[3] = old_channel;
            n = 4;
            break;
        case 1: /* RESET fields are not the target network configuration. */
            code = 4;
            data[0] = 0;
            data[1] = 0xFF;
            data[2] = 0xFF;
            data[3] = 0;
            n = 4;
            break;
        case 2:
            code = 5;
            data[0] = 0;
            n = 1;
            break;
        case 3:
            code = 8;
            data[0] = (uint8_t)APP_PAN_ID;
            data[1] = (uint8_t)(APP_PAN_ID >> 8);
            n = 2;
            break;
        case 4:
            code = 6;
            data[0] = 2;
            data[1] = APP_CHANNEL;
            n = 2;
            break;
        case 5:
            code = 0x0D;
            data[0] = 1;
            data[1] = 0x14;
            n = 2;
            break;
        case 6:
            code = 2;
            break; /* Create network using the settings just acknowledged. */
        default:
            send = false;
            break;
        }
    } else if (join_request >= 0) {
        send = true;
        code = join_request ? 2 : 3;
    } else if ((uint32_t)(now - health_at) > 60000u) {
        send = true;
        health_at = now;
    }
    diag.config_step = step;
    diag.pending_code = pending ? pending_code : 0xFF;
    if (send && command(0, code, data, n)) {
        pending = true;
        pending_code = code;
        diag.pending_code = code;
        sent_at = now;
        if (code == 2 || code == 3)
            join_request = -1;
    }
}
bool ZB_PermitJoin(bool open) {
    if (diag.state != ZB_READY)
        return false;
    join_request = open ? 1 : 0;
    return true;
}
bool ZB_Send(uint16_t address, uint8_t endpoint, const uint8_t data[4]) {
    if (diag.state != ZB_READY || pending || address == 0 || address >= 0xFFF8u || !data)
        return false;
    uint8_t d[16] = {0};
    d[0] = 0;
    d[1] = (uint8_t)address;
    d[2] = (uint8_t)(address >> 8);
    d[3] = endpoint;
    d[4] = sequence++;
    d[5] = 0;
    d[6] = (uint8_t)APP_ZCL_CLUSTER;
    d[7] = (uint8_t)(APP_ZCL_CLUSTER >> 8);
    d[8] = (uint8_t)APP_ZCL_MANUFACTURER;
    d[9] = (uint8_t)(APP_ZCL_MANUFACTURER >> 8);
    d[10] = 1;
    d[11] = APP_ZCL_COMMAND;
    memcpy(d + 12, data, 4);
    return command(2, 0x0F, d, sizeof(d));
}
bool ZB_Resolve(const uint8_t mac[8]) {
    if (diag.state != ZB_READY || pending)
        return false;
    uint8_t d[10] = {0xFD, 0xFF};
    memcpy(d + 2, mac, 8);
    return command(1, 0, d, sizeof(d));
}
bool ZB_Reconfigure(void) {
    if (diag.state == ZB_CONFIGURING)
        return false;
    /* Queue the user's intent; do not require a transient fault flag at keypress time. */
    maintenance_requested = true;
    return true;
}
