#include "fd_app.h"
#include "fd_board.h"
#include "fd_uart.h"
#include "fd_zigbee.h"
#include "fd_cellular.h"
#include "fd_storage.h"
#include "fd_clock.h"
#include "fd_ui.h"
#include <string.h>
extern UART_HandleTypeDef huart3, huart4;
static FdModel model;
static FdModel registration_rollback;
static FdSnapshot loaded;
static AppCandidate candidate;
static bool joining, nvm_fault;
static uint32_t join_started, last_rx, last_save, last_poll, last_telemetry, replies, last_send;
static uint32_t fault_mask;
const FdModel *App_Model(void) {
    return &model;
}
const AppCandidate *App_Candidate(void) {
    return &candidate;
}
bool App_Joining(void) {
    return joining;
}
bool App_StorageFault(void) {
    return nvm_fault;
}
bool App_RequestJoin(void) {
    if (model.fire || joining || candidate.available || !ZB_PermitJoin(true))
        return false;
    memset(&candidate, 0, sizeof(candidate));
    joining = true;
    join_started = HAL_GetTick();
    return true;
}
void App_CancelJoin(void) {
    if (joining || candidate.available)
        (void)ZB_PermitJoin(false);
    joining = false;
    memset(&candidate, 0, sizeof(candidate));
}
bool App_ConfirmJoin(uint8_t id, uint8_t kind) {
    if (!candidate.available || candidate.ambiguous)
        return false;
    registration_rollback = model;
    if (!FD_Register(&model, candidate.mac, candidate.address, id, kind, HAL_GetTick(),
                     Clock_Stamp()))
        return false;
    nvm_fault = !Storage_Save(&model.saved);
    if (nvm_fault) {
        model = registration_rollback;
        return false;
    }
    model.dirty = false;
    last_save = HAL_GetTick();
    App_CancelJoin();
    return true;
}
static void address_notice(const uint8_t mac[8], uint16_t address, uint32_t now) {
    if (FD_Address(&model, mac, address, Clock_Stamp()))
        return;
    if (!joining && !candidate.available)
        return;
    if (candidate.available && memcmp(mac, candidate.mac, 8)) {
        candidate.ambiguous = true;
        joining = false;
        (void)ZB_PermitJoin(false);
        return;
    }
    if (address == 0 || address >= 0xFFF8u)
        return;
    candidate.available = true;
    memcpy(candidate.mac, mac, 8);
    candidate.address = address;
    (void)ZB_PermitJoin(false);
    joining = false;
    (void)now;
}
void ZB_OnFrame(const uint8_t *f, size_t n, uint32_t now) {
    last_rx = now;
    if (f[2] == 0x80 && f[3] == 4 && n == 16)
        address_notice(f + 4, FD_LE16(f + 12), now);
    else if (f[2] == 0x80 && f[3] == 6 && n == 13)
        FD_Leave(&model, f + 4, Clock_Stamp());
    else if (f[2] == 0x81 && f[3] == 0 && n == 17 && f[7] == 0)
        (void)FD_Address(&model, f + 8, FD_LE16(f + 4), Clock_Stamp());
    else if (f[2] == 0x82 && f[3] == 0x0F && n == 21 && FD_LE16(f + 10) == APP_ZCL_CLUSTER &&
             FD_LE16(f + 12) == APP_ZCL_MANUFACTURER && f[15] == APP_ZCL_COMMAND &&
             !(f[4] & 0x10u) && f[9] == 1) {
        if (FD_Report(&model, FD_LE16(f + 5), f[7], f + 16, now, Clock_Stamp()))
            replies |= 1u << (f[16] - 1u);
    }
}
void App_Init(void) {
    HAL_GPIO_WritePin(A7670C_PWK_GPIO_Port, A7670C_PWK_Pin, GPIO_PIN_SET);
    (void)Board_Init();
    uint32_t now = HAL_GetTick();
    Clock_Tick(now);
    bool restored = Storage_Load(&loaded);
    FD_Init(&model, restored ? &loaded : NULL, now);
    FdUart_Init(&huart3, &huart4);
    ZB_Init(now);
    Cell_Init(now);
    UI_Init();
    last_rx = now - 1000;
    last_save = last_poll = last_telemetry = now;
}
static void radio_task(uint32_t now) {
    static unsigned resolver;
    static uint32_t last_resolve;
    if ((uint32_t)(now - last_poll) >= APP_POLL_MS) {
        last_poll = now;
        if (model.fire)
            for (unsigned i = 0; i < APP_NODE_COUNT; ++i)
                if (model.nodes[i].reg.id)
                    replies |= 1u << i;
    }
    if ((uint32_t)(now - last_send) >= 50u)
        for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
            FdNode *node = &model.nodes[i];
            if ((replies & (1u << i)) && node->address_valid) {
                uint8_t payload[4];
                FD_Reply(&model, (uint8_t)(i + 1), payload);
                if (ZB_Send(node->reg.address, node->endpoint, payload)) {
                    replies &= ~(1u << i);
                    last_send = now;
                }
                break;
            }
        }
    if ((uint32_t)(now - last_resolve) >= 5000u) {
        for (unsigned scanned = 0; scanned < APP_NODE_COUNT; ++scanned) {
            FdNode *node = &model.nodes[resolver];
            resolver = (resolver + 1u) % APP_NODE_COUNT;
            if (node->reg.id && !node->address_valid) {
                if (ZB_Resolve(node->reg.mac))
                    last_resolve = now;
                break;
            }
        }
    }
}
void App_Task(void) {
    uint32_t now = HAL_GetTick();
    Clock_Tick(now);
    FdUart_Task();
    ZB_Task(now);
    FD_Tick(&model, now, Clock_Stamp());
    FdKey key = Board_Key(now);
    if (key == KEY_FIRE_MUTE)
        FD_Acknowledge(&model, true, Clock_Stamp());
    if (key == KEY_FAULT_MUTE)
        FD_Acknowledge(&model, false, Clock_Stamp());
    /* The radio join window expires; an already joined candidate waits for Save/Cancel. */
    if (joining && (uint32_t)(now - join_started) >= APP_JOIN_MS)
        App_CancelJoin();
    if ((uint32_t)(now - last_telemetry) >= APP_TELEMETRY_MS) {
        last_telemetry = now;
        Cell_RequestTelemetry();
    }
    uint32_t current_faults = 0;
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
        const FdNode *n = &model.nodes[i];
        if (n->reg.id && (n->offline || n->status != FD_OK)) {
            current_faults |= 1u << i;
            if (!(fault_mask & (1u << i)))
                Cell_QueueFault((uint8_t)(i + 1));
        }
    }
    if (fault_mask != current_faults)
        Cell_RequestTelemetry();
    fault_mask = current_faults;
    static bool previous_fire;
    if (previous_fire != model.fire) {
        previous_fire = model.fire;
        Cell_RequestTelemetry();
        for (unsigned i = 0; i < APP_NODE_COUNT; ++i)
            if (model.nodes[i].reg.id)
                replies |= 1u << i;
    }
    radio_task(now);
    Cell_Task(now, &model);
    bool sys = !Board_MappingOK() || nvm_fault || ZB_Diagnostics()->state != ZB_READY ||
               !Cell_Diagnostics()->registered;
    Board_Outputs(&model, sys, candidate.available ? 2 : (joining ? 1 : 0), last_rx, now);
    UI_Task(key, now);
    Board_DisplayTask(now);
    /* Coalesce changes; flash erase is a bounded synchronous exception, see bring-up notes. */
    if (model.dirty && (uint32_t)(now - last_save) >= 10000u && FdUart_Idle(FD_UART_ZIGBEE) &&
        FdUart_Idle(FD_UART_MODEM)) {
        last_save = now;
        nvm_fault = !Storage_Save(&model.saved);
        if (!nvm_fault)
            model.dirty = false;
    }
}
