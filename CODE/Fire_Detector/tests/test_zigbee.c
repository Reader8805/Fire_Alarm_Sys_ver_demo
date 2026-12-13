#include "fd_zigbee.h"
#include "app_config.h"
#include "fd_uart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t tick;
static uint8_t rx[1024];
static size_t head, tail;
static bool networked = true, wrong_config = true;
static bool boot_without_reset_ack;
static bool reject_reset;
static unsigned setters_since_reset;
static unsigned configs, leaves, opens, closes;
static FdUartStats stats;
uint32_t HAL_GetTick(void) {
    return tick;
}
const FdUartStats *FdUart_Stats(FdUartId id) {
    (void)id;
    return &stats;
}
bool FdUart_Read(FdUartId id, uint8_t *b) {
    (void)id;
    if (tail == head) {
        tail = head = 0;
        return false;
    }
    *b = rx[tail++];
    return true;
}
static void inject(uint8_t type, uint8_t code, const uint8_t *d, size_t n) {
    uint8_t f[257];
    size_t len = E18_Encode(type, code, d, n, f, sizeof(f));
    assert(head + len < sizeof(rx));
    memcpy(rx + head, f, len);
    head += len;
}
bool FdUart_Write(FdUartId id, const void *data, size_t n) {
    (void)id;
    const uint8_t *f = data;
    assert(n >= 5);
    if (f[2] != 0)
        return true;
    if (f[3] == 0) {
        uint8_t d[39] = {0};
        d[0] = networked ? 0 : 0xFF;
        d[10] = wrong_config ? 11 : APP_CHANNEL;
        d[11] = wrong_config ? 0x6C : (uint8_t)APP_PAN_ID;
        d[12] = wrong_config ? 0xD8 : APP_PAN_ID >> 8;
        inject(0, 0, d, sizeof(d));
        return true;
    }
    if (f[3] == 4 && f[4] == 1) {
        ++leaves;
        networked = false;
    }
    if (f[3] == 5 || f[3] == 8 || f[3] == 6 || f[3] == 0x0D) {
        ++configs;
        ++setters_since_reset;
        if (f[3] == 8)
            assert(FD_LE16(f + 4) == 0x2026);
        if (f[3] == 6)
            assert(f[4] == 2 && f[5] == 19);
    }
    if (f[3] == 4 && f[4] == 0) {
        /* Reject invalid RESET parameters exactly as the hardware reported. */
        if (reject_reset || n != 9 || FD_LE16(f + 5) != 0xFFFFu || f[7] != 0) {
            uint8_t invalid = 0xFF;
            inject(0, 4, &invalid, 1);
            return true;
        }
        setters_since_reset = 0;
        networked = false; /* Test requires all setters AFTER reset. */
        wrong_config = false;
        if (boot_without_reset_ack) {
            uint8_t boot[10] = {0};
            inject(0x80, 0, boot, sizeof(boot));
            return true;
        }
    }
    if (f[3] == 2) {
        if (!networked)
            assert(setters_since_reset == 4);
        ++opens;
        networked = true;
    }
    if (f[3] == 3)
        ++closes;
    uint8_t ok = 0;
    inject(0, f[3], &ok, 1);
    return true;
}
void ZB_OnFrame(const uint8_t *f, size_t n, uint32_t now) {
    (void)f;
    (void)n;
    (void)now;
}
static void run(unsigned ms) {
    for (unsigned i = 0; i < ms; ++i)
        ZB_Task(++tick);
}
int main(void) {
    ZB_Init(0);
    run(1100);
    assert(ZB_Diagnostics()->state == ZB_FAULT && ZB_Diagnostics()->config_mismatch);
    assert(!configs && !leaves && !opens);
    assert(ZB_Reconfigure());
    run(5000);
    assert(leaves == 1 && configs == 4 && closes == 1 && opens == 1);
    assert(ZB_Diagnostics()->state == ZB_READY);
    assert(ZB_PermitJoin(true));
    run(10);
    assert(opens == 2 && ZB_Diagnostics()->joining);
    /* Periodic status probe must NOT close a user-opened commissioning window. */
    unsigned prior = closes;
    run(61000);
    assert(closes == prior && ZB_Diagnostics()->joining);
    run(APP_JOIN_MS);
    assert(!ZB_Diagnostics()->joining);
    unsigned prior_configs = configs;
    ZB_Init(tick);
    run(2000);
    assert(ZB_Diagnostics()->state == ZB_READY && configs == prior_configs);
    networked = false;
    boot_without_reset_ack = true;
    ZB_Init(tick);
    run(6000);
    assert(ZB_Diagnostics()->state == ZB_READY && !ZB_Diagnostics()->last_error);
    /* Explicit maintenance during BOOT cannot be rejected by a transient fault flag. */
    networked = true;
    wrong_config = true;
    unsigned count_before = configs;
    ZB_Init(tick);
    assert(ZB_Reconfigure());
    run(6000);
    assert(ZB_Diagnostics()->state == ZB_READY && configs == count_before + 4);
    /* Reconfirming an already correct gateway must only query, not rebuild its network. */
    count_before = configs;
    assert(ZB_Reconfigure());
    run(2000);
    assert(ZB_Diagnostics()->state == ZB_READY && configs == count_before);
    /* Actual device response 55 04 00 04 FF FB: preserve command and failing step. */
    reject_reset = true;
    networked = true;
    wrong_config = true;
    ZB_Init(tick);
    assert(ZB_Reconfigure());
    run(1500);
    assert(ZB_Diagnostics()->state == ZB_FAULT && ZB_Diagnostics()->last_error == 0xFF);
    assert(ZB_Diagnostics()->last_type == 0 && ZB_Diagnostics()->last_code == 4);
    assert(ZB_Diagnostics()->pending_code == 4 && ZB_Diagnostics()->config_step == 1);
    puts("PASS: ZigBee mismatch quarantine, explicit reconfigure, verified startup, join health "
         "probe");
}
