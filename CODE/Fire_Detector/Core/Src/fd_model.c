#include "fd_model.h"
#include <string.h>
#include <stdio.h>
static bool fault(const FdNode *n) {
    return n->offline || n->status != FD_OK;
}
void FD_Log(FdModel *m, uint8_t id, FdEvent event, uint32_t stamp) {
    FdLog *l = &m->saved.logs[m->saved.log_head];
    *l = (FdLog){.time = stamp, .id = id, .event = (uint8_t)event};
    if (id >= 1 && id <= APP_NODE_COUNT) {
        l->status = m->nodes[id - 1].status;
        l->temperature = m->nodes[id - 1].temperature;
    }
    m->saved.log_head = (m->saved.log_head + 1u) % APP_LOG_COUNT;
    if (m->saved.log_count < APP_LOG_COUNT)
        ++m->saved.log_count;
    m->dirty = true;
}
void FD_Init(FdModel *m, const FdSnapshot *saved, uint32_t now) {
    memset(m, 0, sizeof(*m));
    m->boot_ms = now;
    if (saved)
        m->saved = *saved;
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
        m->nodes[i].reg = m->saved.registrations[i];
        /* A persisted address is only a hint. Require fresh 80/04 before accepting data. */
        m->nodes[i].last_seen = now;
        m->nodes[i].endpoint = 1;
    }
}
bool FD_Register(FdModel *m, const uint8_t mac[8], uint16_t address, uint8_t id, uint8_t kind,
                 uint32_t now, uint32_t stamp) {
    if (!mac || id < 1 || id > APP_NODE_COUNT || kind < 1 || kind > 3 || address >= 0xFFF8u ||
        !address)
        return false;
    FdNode *n = &m->nodes[id - 1];
    if (n->reg.id && memcmp(n->reg.mac, mac, 8))
        return false;
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i)
        if (i != id - 1u && m->nodes[i].reg.id &&
            (!memcmp(m->nodes[i].reg.mac, mac, 8) ||
             (m->nodes[i].address_valid && m->nodes[i].reg.address == address)))
            return false;
    memset(n, 0, sizeof(*n));
    memcpy(n->reg.mac, mac, 8);
    n->reg.id = id;
    n->reg.kind = kind;
    n->reg.address = address;
    n->address_valid = true;
    n->last_seen = now;
    n->endpoint = 1;
    m->saved.registrations[id - 1] = n->reg;
    FD_Log(m, id, FD_REGISTERED, stamp);
    return true;
}
bool FD_Address(FdModel *m, const uint8_t mac[8], uint16_t address, uint32_t stamp) {
    if (!mac || address == 0 || address >= 0xFFF8u)
        return false;
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
        FdNode *n = &m->nodes[i];
        if (n->address_valid && n->reg.address == address && memcmp(n->reg.mac, mac, 8))
            n->address_valid = false;
    }
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
        FdNode *n = &m->nodes[i];
        if (n->reg.id && !memcmp(n->reg.mac, mac, 8)) {
            bool changed = n->reg.address != address;
            n->reg.address = address;
            n->address_valid = true;
            m->saved.registrations[i] = n->reg;
            if (changed)
                FD_Log(m, n->reg.id, FD_ADDRESS, stamp);
            return true;
        }
    }
    return false;
}
void FD_Leave(FdModel *m, const uint8_t mac[8], uint32_t stamp) {
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
        FdNode *n = &m->nodes[i];
        if (n->reg.id && !memcmp(n->reg.mac, mac, 8)) {
            if (!n->offline) {
                m->fault_muted = false;
                FD_Log(m, n->reg.id, FD_LEFT, stamp);
            }
            n->offline = true;
            n->address_valid = false;
        }
    }
}
bool FD_Report(FdModel *m, uint16_t source, uint8_t endpoint, const uint8_t d[4], uint32_t now,
               uint32_t stamp) {
    if (!d || d[0] < 1 || d[0] > APP_NODE_COUNT || d[1] > 2 || (d[2] != 0 && d[2] != 0xFF) ||
        d[3] > 75 || !endpoint || endpoint > 240)
        goto reject;
    FdNode *n = &m->nodes[d[0] - 1];
    if (!n->reg.id || !n->address_valid || n->reg.address != source)
        goto reject;
    if (n->reg.kind != FD_SMOKE && d[3] != 0)
        goto reject;
    if (n->reg.kind == FD_SOUNDER && d[2] != 0)
        goto reject;
    bool old_fire = n->fire, old_fault = fault(n);
    n->seen = true;
    n->last_seen = now;
    n->offline = false;
    n->status = d[1];
    n->fire = d[2] == 0xFF;
    n->temperature = d[3];
    n->endpoint = endpoint;
    if (n->fire != old_fire) {
        if (n->fire)
            m->fire_muted = false;
        FD_Log(m, d[0], n->fire ? FD_FIRE_ON : FD_FIRE_OFF, stamp);
    }
    if (fault(n) != old_fault) {
        if (fault(n))
            m->fault_muted = false;
        FD_Log(m, d[0], fault(n) ? FD_FAULT_ON : FD_FAULT_OFF, stamp);
    }
    FD_Tick(m, now, stamp);
    return true;
reject:
    ++m->rejected;
    return false;
}
void FD_Tick(FdModel *m, uint32_t now, uint32_t stamp) {
    m->fire = false;
    m->fault = false;
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
        FdNode *n = &m->nodes[i];
        if (!n->reg.id)
            continue;
        uint32_t timeout =
            n->reg.kind == FD_SOUNDER ? APP_SOUNDER_TIMEOUT_MS : APP_SENSOR_TIMEOUT_MS;
        if (!n->offline && (uint32_t)(now - n->last_seen) >= timeout) {
            bool was_fault = fault(n);
            n->offline = true;
            if (!was_fault) {
                m->fault_muted = false;
                FD_Log(m, n->reg.id, FD_FAULT_ON, stamp);
            }
        }
        m->fire |= n->fire;
        m->fault |= fault(n);
    }
    if (!m->fire)
        m->fire_muted = false;
    if (!m->fault)
        m->fault_muted = false;
}
void FD_Acknowledge(FdModel *m, bool fire, uint32_t stamp) {
    if (fire && m->fire)
        m->fire_muted = true;
    if (!fire && m->fault)
        m->fault_muted = true;
    FD_Log(m, 0, fire ? FD_ACK_FIRE : FD_ACK_FAULT, stamp);
}
void FD_Reply(const FdModel *m, uint8_t id, uint8_t out[4]) {
    out[0] = id;
    out[1] = m->fire ? 0xFF : 0;
    out[2] = out[3] = 0;
}
static size_t telemetry_range(const FdModel *m, unsigned first, unsigned end, char *out,
                              size_t cap) {
    unsigned total = 0, online = 0;
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
        const FdNode *n = &m->nodes[i];
        if (n->reg.id) {
            ++total;
            if (n->seen && !n->offline)
                ++online;
        }
    }
    int r =
        snprintf(out, cap,
                 "{\"system_alarm\":%s,\"system_fault\":%s,\"device_count\":%u,\"online_count\":%u",
                 m->fire ? "true" : "false", m->fault ? "true" : "false", total, online);
    if (r < 0 || (size_t)r >= cap)
        return 0;
    size_t used = (size_t)r;
    for (unsigned i = first; i < end; ++i) {
        const FdNode *n = &m->nodes[i];
        if (!n->reg.id)
            continue;
        r = snprintf(out + used, cap - used,
                     ",\"d%02u_used\":%s,\"d%02u_kind\":%u,\"d%02u_status\":%u,\"d%02u_alarm\":%s,"
                     "\"d%02u_temp\":%u",
                     i + 1, n->reg.id ? "true" : "false", i + 1, n->reg.kind, i + 1,
                     n->offline ? 3u : n->status, i + 1, n->fire ? "true" : "false", i + 1,
                     n->temperature);
        if (r < 0 || (size_t)r >= cap - used)
            return 0;
        used += (size_t)r;
    }
    if (used + 2 > cap)
        return 0;
    out[used++] = '}';
    out[used] = 0;
    return used;
}

size_t FD_Telemetry(const FdModel *m, char *out, size_t cap) {
    return telemetry_range(m, 0, APP_NODE_COUNT, out, cap);
}
size_t FD_TelemetryPage(const FdModel *m, unsigned page, char *out, size_t cap) {
    if (page >= 6)
        return 0;
    unsigned first = page * 5, end = first + 5;
    if (page) {
        bool any = false;
        for (unsigned i = first; i < end; ++i)
            any |= m->nodes[i].reg.id != 0;
        if (!any)
            return 0;
    }
    return telemetry_range(m, first, end, out, cap);
}
