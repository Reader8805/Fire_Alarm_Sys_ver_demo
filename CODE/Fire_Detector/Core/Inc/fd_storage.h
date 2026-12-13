#ifndef FD_STORAGE_H
#define FD_STORAGE_H
#include "fd_model.h"
/** [out] validated snapshot. @return false if both slots empty/corrupt. */
bool Storage_Load(FdSnapshot *out);
/** [in] snapshot. [out] commit to alternate 2KB page, CRC and commit marker last.
 * @return false on flash error. Main context only; erasing stalls flash execution. */
bool Storage_Save(const FdSnapshot *snapshot);
/** [in] arbitrary bytes. @return IEEE CRC32 (also used by host tests). */
uint32_t Storage_CRC(const void *data, size_t size);
#endif
