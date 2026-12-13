#ifndef FD_UI_H
#define FD_UI_H
#include "fd_board.h"
/** [out] reset UI page and selection state. */
void UI_Init(void);
/** [in] one debounced key and now ms. [out] UI actions and desired LCD lines. */
void UI_Task(FdKey key, uint32_t now);
#endif
