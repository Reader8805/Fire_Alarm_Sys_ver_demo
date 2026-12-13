#include "fd_ui.h"
#include "fd_app.h"
#include "fd_zigbee.h"
#include "fd_cellular.h"
#include "fd_clock.h"
#include <stdio.h>
typedef enum {
    UI_HOME,
    UI_DEVICES,
    UI_LOGS,
    UI_MAINT,
    UI_ZB_CONFIRM,
    UI_JOIN_WAIT,
    UI_JOIN_ID,
    UI_JOIN_KIND,
    UI_ERROR,
    UI_ZB_PROGRESS,
    UI_ZB_ERROR
} Page;
static Page page;
static unsigned selection, id, kind;
static uint32_t rendered;
static bool previous_fire;
static const char *event_name(unsigned event) {
    static const char *const names[] = {"?",        "REGISTER",  "FIRE ON",    "FIRE OFF",
                                        "FAULT ON", "FAULT OFF", "SHORT ADDR", "LEFT",
                                        "ACK FIRE", "ACK FAULT"};
    return event < sizeof(names) / sizeof(names[0]) ? names[event] : "?";
}
static void row(unsigned n, const char *text) {
    Board_Line(n, text);
}
void UI_Init(void) {
    page = UI_HOME;
    id = 1;
    kind = 1;
}
void UI_Task(FdKey key, uint32_t now) {
    const FdModel *m = App_Model();
    const AppCandidate *candidate = App_Candidate();
    if (m->fire && !previous_fire) {
        App_CancelJoin();
        page = UI_HOME;
        selection = 0;
    }
    previous_fire = m->fire;
    if (key == KEY_JOIN && !m->fire) {
        if (App_RequestJoin())
            page = UI_JOIN_WAIT;
        else
            page = UI_ERROR;
    } else if (key == KEY_CANCEL) {
        if (App_Joining() || candidate->available)
            App_CancelJoin();
        page = UI_HOME;
    } else if (key == KEY_MENU && page <= UI_MAINT) {
        page = page == UI_HOME
                   ? UI_DEVICES
                   : (page == UI_DEVICES ? UI_LOGS : (page == UI_LOGS ? UI_MAINT : UI_HOME));
        selection = 0;
    }
    if (page == UI_JOIN_WAIT && candidate->available) {
        page = UI_JOIN_ID;
        id = 1;
        while (id < APP_NODE_COUNT && m->nodes[id - 1].reg.id)
            ++id;
    }
    if (page == UI_JOIN_WAIT && !App_Joining())
        page = UI_HOME;
    if (page >= UI_JOIN_ID && page <= UI_JOIN_KIND &&
        (!candidate->available || candidate->ambiguous))
        page = UI_ERROR;
    if (key == KEY_UP || key == KEY_DOWN) {
        bool up = key == KEY_UP;
        if (page == UI_JOIN_ID)
            id = up ? (id % APP_NODE_COUNT + 1) : ((id + APP_NODE_COUNT - 2) % APP_NODE_COUNT + 1);
        else if (page == UI_JOIN_KIND)
            kind = up ? (kind % 3 + 1) : ((kind + 1) % 3 + 1);
        else {
            unsigned count = page == UI_DEVICES ? APP_NODE_COUNT : APP_LOG_COUNT;
            selection = up ? (selection + 1) % count : (selection + count - 1) % count;
        }
    }
    if (key == KEY_ENTER) {
        if (page == UI_HOME && !m->fire)
            Cell_RequestTelemetry(); /* Gui ngay, khong phai doi chu ky 10 phut. */
        else if (page == UI_MAINT)
            page = UI_ZB_CONFIRM;
        else if (page == UI_ZB_CONFIRM)
            page = ZB_Reconfigure() ? UI_ZB_PROGRESS : UI_ZB_ERROR;
        else if (page == UI_JOIN_ID) {
            page = UI_JOIN_KIND;
            kind = 1;
        } else if (page == UI_JOIN_KIND)
            page = App_ConfirmJoin((uint8_t)id, (uint8_t)kind) ? UI_HOME : UI_ERROR;
        else if (page == UI_ERROR || page == UI_ZB_ERROR) {
            App_CancelJoin();
            page = UI_HOME;
        }
    }
    if (page == UI_ZB_PROGRESS && key != KEY_ENTER) {
        if (ZB_Diagnostics()->state == ZB_READY)
            page = UI_MAINT;
        else if (ZB_Diagnostics()->state == ZB_FAULT)
            page = UI_ZB_ERROR;
    }
    if (key == KEY_NONE && (uint32_t)(now - rendered) < 250)
        return;
    rendered = now;
    char s[64];
    for (unsigned r = 0; r < 4; ++r)
        row(r, "");
    if (page == UI_ZB_PROGRESS || page == UI_ZB_ERROR) {
        row(0, page == UI_ZB_PROGRESS ? "DANG CAU HINH ZIGBEE" : "LOI CAU HINH ZIGBEE");
        (void)snprintf(s, sizeof(s), "ZB %u ERR %02X S:%u", ZB_Diagnostics()->state,
                       ZB_Diagnostics()->last_error, ZB_Diagnostics()->config_step);
        row(1, s);
        (void)snprintf(s, sizeof(s), "CH:%02u PAN:%04X T:%u", ZB_Diagnostics()->actual_channel,
                       ZB_Diagnostics()->actual_pan, ZB_Diagnostics()->actual_type);
        row(2, s);
        row(3, page == UI_ZB_PROGRESS ? "Cho phan hoi E18..." : "PB5: Ve man chinh");
        return;
    }
    if (page == UI_MAINT) {
        (void)snprintf(s, sizeof(s), "ZB %u ERR %02X", ZB_Diagnostics()->state,
                       ZB_Diagnostics()->last_error);
        row(0, s);
        (void)snprintf(s, sizeof(s), "RX %lu BAD %lu", (unsigned long)ZB_Diagnostics()->frames,
                       (unsigned long)ZB_Diagnostics()->parser.bad_checksum);
        row(1, s);
        row(2, Board_MappingOK() ? "PIN MAP OK" : "PIN MAP SAI .IOC");
        if (ZB_Diagnostics()->status_valid)
            (void)snprintf(s, sizeof(s), "CH:%02u PAN:%04X T:%u", ZB_Diagnostics()->actual_channel,
                           ZB_Diagnostics()->actual_pan, ZB_Diagnostics()->actual_type);
        else
            (void)snprintf(s, sizeof(s), "R:%02X%02X TX:%02X S:%u", ZB_Diagnostics()->last_type,
                           ZB_Diagnostics()->last_code, ZB_Diagnostics()->pending_code,
                           ZB_Diagnostics()->config_step);
        row(3, s);
        return;
    }
    if (page == UI_ZB_CONFIRM) {
        row(0, "TAO LAI MANG ZIGBEE?");
        row(1, "CAC NODE CAN JOIN LAI");
        row(2, "CHI KHI SAI PAN/KENH");
        row(3, "PB9:Dong y PB5:Huy");
        return;
    }
    if (page == UI_JOIN_WAIT) {
        row(0, "MO MANG 180s");
        row(1, ZB_Diagnostics()->joining ? "Bat 1 thiet bi moi" : "Dang mo mang...");
        row(3, "PB5: Huy");
        return;
    }
    if (page == UI_JOIN_ID || page == UI_JOIN_KIND) {
        (void)snprintf(s, sizeof(s), "JOIN Addr %04X", candidate->address);
        row(0, s);
        (void)snprintf(s, sizeof(s), "So TB: %02u %s", id, page == UI_JOIN_ID ? "<" : "");
        row(1, s);
        (void)snprintf(s, sizeof(s), "Loai: %u %s", kind, page == UI_JOIN_KIND ? "<" : "");
        row(2, s);
        row(3, "UP/DN ENTER PB5:Huy");
        return;
    }
    if (page == UI_ERROR) {
        row(0, "KHONG THE DANG KY");
        row(1, candidate->ambiguous ? "Nhieu TB: join lai" : "ID/MAC/NVM/ZB busy");
        row(3, "PB9: Dong / Thu lai");
        return;
    }
    if (page == UI_DEVICES) {
        unsigned slot = selection % APP_NODE_COUNT;
        const FdNode *n = &m->nodes[slot];
        (void)snprintf(s, sizeof(s), "TB %02u %s", slot + 1,
                       n->reg.id ? "DA DANG KY" : "CHUA SU DUNG");
        row(0, s);
        (void)snprintf(s, sizeof(s), "Loai %u Addr %04X", n->reg.kind, n->reg.address);
        row(1, s);
        (void)snprintf(s, sizeof(s), "%02X%02X%02X%02X%02X%02X%02X%02X", n->reg.mac[7],
                       n->reg.mac[6], n->reg.mac[5], n->reg.mac[4], n->reg.mac[3], n->reg.mac[2],
                       n->reg.mac[1], n->reg.mac[0]);
        row(2, s);
        row(3, n->offline ? "MAT LIEN LAC"
                          : (!n->address_valid ? "CHO XAC MINH MAC" : "UP/DN MENU: Nhat ky"));
        return;
    }
    if (page == UI_LOGS) {
        if (!m->saved.log_count) {
            row(0, "CHUA CO NHAT KY");
            return;
        }
        unsigned offset = selection % m->saved.log_count;
        unsigned index = (m->saved.log_head + APP_LOG_COUNT - 1 - offset) % APP_LOG_COUNT;
        const FdLog *l = &m->saved.logs[index];
        Clock_Format(l->time, s, sizeof(s));
        row(0, s);
        (void)snprintf(s, sizeof(s), "TB %02u %s", l->id, event_name(l->event));
        row(1, s);
        (void)snprintf(s, sizeof(s), "Status %u Temp %uC", l->status, l->temperature);
        row(2, s);
        row(3, "UP/DN MENU: Thoat");
        return;
    }
    if (m->fire) {
        unsigned active[APP_NODE_COUNT], count = 0;
        for (unsigned i = 0; i < APP_NODE_COUNT; ++i)
            if (m->nodes[i].fire)
                active[count++] = i;
        unsigned slot = active[selection % count];
        const FdNode *n = &m->nodes[slot];
        row(0, "!!! CANH BAO CHAY !!!");
        (void)snprintf(s, sizeof(s), "TB %02u Loai %u %uC", slot + 1, n->reg.kind, n->temperature);
        row(1, s);
        Clock_Format(Clock_Stamp(), s, sizeof(s));
        row(2, s);
        row(3, m->fire_muted ? "DA TAT DAU RA CHAY" : "PB6: Tat dau ra");
        return;
    }
    Clock_Format(Clock_Stamp(), s, sizeof(s));
    row(0, s);
    row(1, APP_SITE_NAME);
    if (!Board_MappingOK())
        row(2, "SUA IOC: REL1 / OUT1");
    else if (ZB_Diagnostics()->config_mismatch)
        row(2, "ZB: SAI PAN/KENH");
    else if (ZB_Diagnostics()->state != ZB_READY)
        row(2, "ZIGBEE CHUA SAN SANG");
    else if (App_StorageFault())
        row(2, "LOI LUU FLASH");
    else
        row(2, m->fault ? "CO LOI THIET BI" : "HE THONG BINH THUONG");
    row(3, Cell_Diagnostics()->mqtt_connected
               ? "MQTT OK PB9:Gui ngay"
               : (Cell_Diagnostics()->configured ? "MQTT CHUA KET NOI" : "MQTT CHUA CAU HINH"));
}
