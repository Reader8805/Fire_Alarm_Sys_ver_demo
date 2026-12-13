#include "fd_protocol.h"
bool E18_Parse(E18Parser *p, uint8_t b, uint32_t now) {
    if (p->used && (uint32_t)(now - p->last_ms) > 100u) {
        p->used = 0;
        ++p->timed_out;
    }
    p->last_ms = now;
    if (!p->used) {
        if (b == 0x55)
            p->bytes[p->used++] = b;
        return false;
    }
    if (p->used == 1) {
        if (b < 3) {
            p->used = 0;
            ++p->bad_length;
            return false;
        }
        p->expected = (uint16_t)b + 2u;
    }
    p->bytes[p->used++] = b;
    if (p->used != p->expected)
        return false;
    uint8_t check = 0;
    for (unsigned i = 2; i < p->used; ++i)
        check ^= p->bytes[i];
    p->used = 0;
    if (check) {
        ++p->bad_checksum;
        return false;
    }
    return true;
}
size_t E18_Encode(uint8_t type, uint8_t code, const uint8_t *d, size_t n, uint8_t *out,
                  size_t cap) {
    if (n > 252 || cap < n + 5 || !out || (n && !d))
        return 0;
    out[0] = 0x55;
    out[1] = (uint8_t)(n + 3);
    out[2] = type;
    out[3] = code;
    uint8_t cs = type ^ code;
    for (size_t i = 0; i < n; ++i) {
        out[4 + i] = d[i];
        cs ^= d[i];
    }
    out[4 + n] = cs;
    return n + 5;
}
