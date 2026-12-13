#ifndef FD_APP_H
#define FD_APP_H
#include "fd_model.h"
typedef struct {
    /* Once captured, retained past the radio window until Save/Cancel (or new fire alarm). */
    bool available, ambiguous;
    uint8_t mac[8];
    uint16_t address;
} AppCandidate;
/** [in] none; HAL clock/GPIO/UART init MUST run first. [out] initialize all modules. */
void App_Init(void);
/** [in] none. [out] one cooperative scheduling pass; call continuously from main. */
void App_Task(void);
/** [out] start one-device commissioning. @return false if busy or ZigBee unavailable. */
bool App_RequestJoin(void);
/** [out] close permit join, discard uncommitted candidate. Does not erase device registry. */
void App_CancelJoin(void);
/** [in] id 1..30, kind 1..3. [out] bind current candidate and persist registry.
 * @return true only after verified flash commit. */
bool App_ConfirmJoin(uint8_t id, uint8_t kind);
const AppCandidate *App_Candidate(void);
const FdModel *App_Model(void);
bool App_Joining(void);
bool App_StorageFault(void);
#endif
