/** @file fd_protocol.h @brief E18 framing: 55 length type code data XOR8. */
#ifndef FD_PROTOCOL_H
#define FD_PROTOCOL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {
    uint8_t bytes[257];
    uint16_t used, expected;
    uint32_t last_ms;
    uint32_t bad_checksum, bad_length, timed_out;
} E18Parser;
/** [in/out] p; [in] one UART byte and uptime; [out] completed frame in p->bytes.
 * @return true ONLY on bounded, complete frame with valid XOR. Consume before next byte. */
bool E18_Parse(E18Parser *p, uint8_t byte, uint32_t now);
/** [in] type/code/data count <=252; [out] frame buffer.
 * @return complete frame size, or 0 on invalid arguments/capacity. */
size_t E18_Encode(uint8_t type, uint8_t code, const uint8_t *data, size_t size, uint8_t *out,
                  size_t cap);
static inline uint16_t FD_LE16(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}
#endif
