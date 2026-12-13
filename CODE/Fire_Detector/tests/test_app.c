#include "fd_app.h"
#include "fd_ui.h"
#include "fd_board.h"
#include "fd_uart.h"
#include "fd_zigbee.h"
#include "fd_storage.h"
#include "fd_cellular.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
GPIO_TypeDef test_gpio[5];
UART_HandleTypeDef huart3 = {0}, huart4 = {1};
static uint32_t tick;
static uint8_t rx[4096];
static size_t head, tail;
static FdKey next_key;
static bool storage_fail, stored, fire_output, fault_output;
static FdSnapshot saved;
static FdUartStats stats;
static CellDiagnostics cellular = {.registered = true};
static uint8_t mac1[8] = {1}, mac2[8] = {2}, mac3[8] = {3};
static unsigned unicasts, open_commands, closed_commands;
static char screen[4][64];
uint32_t HAL_GetTick(void) {
    return tick;
}
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s) {
    (void)p;
    (void)pin;
    (void)s;
}
bool Board_Init(void) {
    return true;
}
bool Board_MappingOK(void) {
    return true;
}
bool Board_ACPresent(void) {
    return true;
}
FdKey Board_Key(uint32_t now) {
    (void)now;
    FdKey k = next_key;
    next_key = KEY_NONE;
    return k;
}
void Board_Outputs(const FdModel *m, bool sys, uint8_t join, uint32_t rx_ms, uint32_t now) {
    (void)sys;
    (void)join;
    (void)rx_ms;
    (void)now;
    fire_output = m->fire && !m->fire_muted;
    fault_output = m->fault && !m->fault_muted;
}
void Board_Line(unsigned r, const char *s) {
    snprintf(screen[r], sizeof(screen[r]), "%s", s);
}
void Board_DisplayTask(uint32_t now) {
    (void)now;
}
bool Storage_Load(FdSnapshot *s) {
    if (stored)
        *s = saved;
    return stored;
}
bool Storage_Save(const FdSnapshot *s) {
    if (storage_fail)
        return false;
    saved = *s;
    stored = true;
    return true;
}
void Cell_Init(uint32_t now) {
    (void)now;
}
void Cell_Task(uint32_t now, const FdModel *m) {
    (void)now;
    (void)m;
}
void Cell_QueueFault(uint8_t id) {
    (void)id;
}
void Cell_RequestTelemetry(void) {
}
const CellDiagnostics *Cell_Diagnostics(void) {
    return &cellular;
}
void FdUart_Init(UART_HandleTypeDef *z, UART_HandleTypeDef *m) {
    (void)z;
    (void)m;
    head = tail = 0;
}
bool FdUart_Idle(FdUartId id) {
    (void)id;
    return true;
}
void FdUart_Task(void) {
}
const FdUartStats *FdUart_Stats(FdUartId id) {
    (void)id;
    return &stats;
}
bool FdUart_Read(FdUartId id, uint8_t *b) {
    assert(id == FD_UART_ZIGBEE);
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
    assert(len && head + len < sizeof(rx));
    memcpy(rx + head, f, len);
    head += len;
}
bool FdUart_Write(FdUartId id, const void *data, size_t n) {
    assert(id == FD_UART_ZIGBEE && n >= 5);
    const uint8_t *f = data;
    if (f[2] == 0 && f[3] == 0) {
        uint8_t status[39] = {0};
        status[10] = APP_CHANNEL;
        status[11] = (uint8_t)APP_PAN_ID;
        status[12] = APP_PAN_ID >> 8;
        inject(0, 0, status, sizeof(status));
    } else if (f[2] == 0) {
        uint8_t ok = 0;
        inject(0, f[3], &ok, 1);
        if (f[3] == 2)
            ++open_commands;
        if (f[3] == 3)
            ++closed_commands;
    } else if (f[2] == 2) {
        assert(n == 21 && f[3] == 0x0F && f[15] == APP_ZCL_COMMAND);
        ++unicasts;
    }
    return true;
}
static void run(unsigned ms) {
    for (unsigned i = 0; i < ms; ++i) {
        ++tick;
        App_Task();
    }
}
static void key(FdKey k) {
    next_key = k;
    run(1);
}
static void join_notice(const uint8_t mac[8], uint16_t address) {
    uint8_t d[11];
    memcpy(d, mac, 8);
    d[8] = (uint8_t)address;
    d[9] = address >> 8;
    d[10] = 3;
    inject(0x80, 4, d, sizeof(d));
    run(5);
}
static void report(uint16_t address, uint8_t id, uint8_t alarm) {
    uint8_t d[16] = {0};
    d[1] = (uint8_t)address;
    d[2] = address >> 8;
    d[3] = 1;
    d[5] = 1;
    d[6] = (uint8_t)APP_ZCL_CLUSTER;
    d[7] = APP_ZCL_CLUSTER >> 8;
    d[8] = (uint8_t)APP_ZCL_MANUFACTURER;
    d[9] = APP_ZCL_MANUFACTURER >> 8;
    d[11] = APP_ZCL_COMMAND;
    d[12] = id;
    d[13] = 0;
    d[14] = alarm;
    d[15] = 25;
    inject(0x82, 0x0F, d, sizeof(d));
    run(5);
}
int main(void) {
    App_Init();
    run(1100);
    assert(ZB_Diagnostics()->state == ZB_READY);
    assert(closed_commands && !open_commands);
    /* Unregistered joins outside commissioning cannot create devices. */
    join_notice(mac1, 0x1234);
    assert(!App_Candidate()->available);
    key(KEY_JOIN);
    run(5);
    assert(open_commands == 1);
    join_notice(mac1, 0x1234);
    assert(App_Candidate()->available);
    /* Closing the 180s radio window must not discard a node waiting for registration. */
    run(APP_JOIN_MS + 1);
    assert(App_Candidate()->available && !App_Joining());
    assert(strstr(screen[0], "JOIN Addr"));
    key(KEY_ENTER); /* Select kind. */
    run(APP_JOIN_MS + 1);
    assert(App_Candidate()->available && strstr(screen[2], "<"));
    key(KEY_ENTER); /* Save even after the original join window has expired. */
    assert(App_Model()->nodes[0].reg.id == 1 && stored);
    key(KEY_JOIN);
    run(5);
    join_notice(mac2, 0x5678);
    key(KEY_ENTER);
    key(KEY_ENTER);
    assert(App_Model()->nodes[1].reg.id == 2);
    report(0x1234, 1, 0xFF);
    assert(fire_output);
    report(0x5678, 2, 0);
    assert(fire_output);
    key(KEY_FIRE_MUTE);
    assert(!fire_output && App_Model()->fire);
    report(0x5678, 2, 0xFF);
    assert(fire_output);
    run(100);
    assert(unicasts > 0);
    /* Existing MAC can change short address without changing registered ID. */
    join_notice(mac1, 0x2222);
    assert(App_Model()->nodes[0].reg.address == 0x2222);
    uint32_t rejected = App_Model()->rejected;
    report(0x1234, 1, 0);
    assert(App_Model()->rejected == rejected + 1);
    report(0x2222, 1, 0);
    report(0x5678, 2, 0);
    assert(!fire_output);
    /* Registration save failure rolls RAM back and is visible to the UI. */
    key(KEY_JOIN);
    run(5);
    join_notice(mac3, 0x7777);
    storage_fail = true;
    key(KEY_ENTER);
    key(KEY_ENTER);
    assert(!App_Model()->nodes[2].reg.id && App_StorageFault());
    storage_fail = false;
    App_CancelJoin();
    /* With no new candidate, the 180s window must still close normally. */
    key(KEY_CANCEL);
    key(KEY_JOIN);
    run(APP_JOIN_MS + 1);
    assert(!App_Joining() && !App_Candidate()->available);
    /* Two unknown nodes during one registration are ambiguous; never silently bind one. */
    assert(App_RequestJoin());
    run(5);
    join_notice(mac3, 0x7777);
    uint8_t mac4[8] = {4};
    join_notice(mac4, 0x8888);
    assert(App_Candidate()->ambiguous);
    assert(!App_ConfirmJoin(3, 1));
    key(KEY_CANCEL);
    assert(!App_Candidate()->available);
    run(APP_SENSOR_TIMEOUT_MS + 1);
    assert(App_Model()->fault && fault_output);
    UI_Init();
    key(KEY_MENU);
    key(KEY_MENU);
    key(KEY_MENU);
    key(KEY_ENTER);
    assert(!strcmp(screen[0], "TAO LAI MANG ZIGBEE?"));
    key(KEY_ENTER);
    assert(!strcmp(screen[0], "DANG CAU HINH ZIGBEE"));
    run(1000);
    assert(strstr(screen[0], "ZB 2") && !strstr(screen[0], "DANG KY"));
    puts("PASS: app/UI commissioning, persistence rollback, source checks, remap, aggregate "
         "outputs, offline faults");
}
