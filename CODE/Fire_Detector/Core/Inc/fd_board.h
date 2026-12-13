#ifndef FD_BOARD_H
#define FD_BOARD_H
#include "fd_model.h"
typedef enum {
    KEY_NONE,
    KEY_MENU,
    KEY_DOWN,
    KEY_UP,
    KEY_CANCEL,
    KEY_FIRE_MUTE,
    KEY_FAULT_MUTE,
    KEY_JOIN,
    KEY_ENTER
} FdKey;
/** [out] deenergize relay, disable unused outputs, clear LEDs. No pin-mode changes.
 * @return false if generated output mapping disagrees with selected PCB. */
bool Board_Init(void);
/** [in] now ms. @return one debounced active-low press, no blocking delay. */
FdKey Board_Key(uint32_t now);
/** [in] model, system faults, join state (0=off,1=open,2=candidate), RX blink.
 * [out] aggregate relays, buzzer, active-low panel and device LEDs. */
void Board_Outputs(const FdModel *m, bool system_fault, uint8_t join_state, uint32_t rx_ms,
                   uint32_t now);
/** [in] physical row 0..3, text. [out] desired 20-char row (padded). */
void Board_Line(unsigned row, const char *text);
/** [out] at most ONE LCD character or cursor update per call. */
void Board_DisplayTask(uint32_t now);
bool Board_MappingOK(void);
bool Board_ACPresent(void);
#endif
