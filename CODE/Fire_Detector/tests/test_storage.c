#include "fd_storage.h"
#include "stm32f1xx_hal.h"
#include <windows.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
static int writes_left = -1;
static unsigned writes;
HAL_StatusTypeDef HAL_FLASH_Unlock(void) {
    return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Lock(void) {
    return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *error) {
    (void)error;
    assert(e->NbPages == 1);
    memset((void *)(uintptr_t)e->PageAddress, 0xFF, 2048);
    return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data) {
    (void)type;
    if (writes_left == 0)
        return HAL_ERROR;
    if (writes_left > 0)
        --writes_left;
    uint16_t *dest = (uint16_t *)(uintptr_t)addr;
    uint16_t value = (uint16_t)data;
    assert((*dest & value) == value);
    *dest = value;
    ++writes;
    return HAL_OK;
}
int main(void) {
    void *base = VirtualAlloc((void *)(uintptr_t)0x08070000u, 65536, MEM_RESERVE | MEM_COMMIT,
                              PAGE_READWRITE);
    assert(base == (void *)(uintptr_t)0x08070000u);
    uint8_t original[4096];
    FdSnapshot first = {0}, second = {0}, readback;
    first.registrations[0] = (FdRegistration){.mac = {1}, .id = 1, .kind = 1, .address = 0x1234};
    second = first;
    second.registrations[1] = (FdRegistration){.mac = {2}, .id = 2, .kind = 2, .address = 0x5678};
    memset((void *)(uintptr_t)APP_FLASH_SLOT0, 0xFF, 4096);
    assert(!Storage_Load(&readback));
    assert(Storage_Save(&first));
    assert(Storage_Load(&readback));
    assert(!memcmp(&readback, &first, sizeof(first)));
    memcpy(original, (void *)(uintptr_t)APP_FLASH_SLOT0, 4096);
    writes = 0;
    assert(Storage_Save(&second));
    unsigned full_writes = writes;
    assert(full_writes > 100);
    /* Every interrupted halfword write must leave the previously committed record readable. */
    for (unsigned cut = 0; cut < full_writes; ++cut) {
        memcpy((void *)(uintptr_t)APP_FLASH_SLOT0, original, 4096);
        writes_left = -1;
        assert(Storage_Load(&readback));
        writes_left = (int)cut;
        assert(!Storage_Save(&second));
        assert(Storage_Load(&readback));
        assert(!memcmp(&readback, &first, sizeof(first)));
    }
    writes_left = -1;
    assert(Storage_Save(&second));
    assert(Storage_Load(&readback));
    assert(!memcmp(&readback, &second, sizeof(second)));
    /* Corrupt newest slot: fall back to older snapshot, do not load a partial registry. */
    ((uint8_t *)(uintptr_t)APP_FLASH_SLOT1)[32] ^= 1;
    assert(Storage_Load(&readback));
    assert(!memcmp(&readback, &first, sizeof(first)));
    puts("PASS: dual-slot persistence, every halfword power-cut, CRC fallback");
    VirtualFree(base, 0, MEM_RELEASE);
}
