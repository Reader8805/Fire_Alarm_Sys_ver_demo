#include "fd_storage.h"
#include "main.h"
#include <string.h>
#define STORAGE_MAGIC 0x46443131u
#define STORAGE_VERSION 1u
typedef struct {
    uint32_t magic, version, generation, crc;
    FdSnapshot data;
    uint32_t committed;
} Record;
_Static_assert(sizeof(Record) <= APP_FLASH_PAGE_SIZE, "Snapshot exceeds reserved flash page");
static Record next_record;
static uint32_t active_address, generation;
uint32_t Storage_CRC(const void *data, size_t n) {
    uint32_t crc = 0xFFFFFFFFu;
    const uint8_t *p = data;
    for (size_t i = 0; i < n; ++i) {
        crc ^= p[i];
        for (unsigned b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ ((0u - (crc & 1u)) & 0xEDB88320u);
    }
    return ~crc;
}
static uint32_t record_crc(const Record *r) {
    return Storage_CRC(&r->version, offsetof(Record, committed) - offsetof(Record, version));
}
static bool valid(const Record *r) {
    if (r->magic != STORAGE_MAGIC || r->version != STORAGE_VERSION || r->committed != 0 ||
        r->data.log_count > APP_LOG_COUNT || r->data.log_head >= APP_LOG_COUNT)
        return false;
    Record *scratch = &next_record;
    memcpy(scratch, r, sizeof(*r));
    uint32_t crc = scratch->crc;
    scratch->crc = 0;
    if (record_crc(scratch) != crc)
        return false;
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
        const FdRegistration *n = &r->data.registrations[i];
        if (n->id && (n->id != i + 1 || n->kind < 1 || n->kind > 3 || n->address == 0 ||
                      n->address >= 0xFFF8u))
            return false;
        for (unsigned j = 0; j < i && n->id; ++j)
            if (r->data.registrations[j].id && !memcmp(n->mac, r->data.registrations[j].mac, 8))
                return false;
    }
    return true;
}
bool Storage_Load(FdSnapshot *out) {
    const Record *a = (const Record *)(uintptr_t)APP_FLASH_SLOT0,
                 *b = (const Record *)(uintptr_t)APP_FLASH_SLOT1, *chosen = NULL;
    bool va = valid(a), vb = valid(b);
    if (va)
        chosen = a;
    if (vb && (!va || (int32_t)(b->generation - a->generation) > 0))
        chosen = b;
    if (!chosen) {
        active_address = 0;
        generation = 0;
        return false;
    }
    memcpy(out, &chosen->data, sizeof(*out));
    active_address = (uint32_t)(uintptr_t)chosen;
    generation = chosen->generation;
    return true;
}
bool Storage_Save(const FdSnapshot *snapshot) {
    uint32_t target = active_address == APP_FLASH_SLOT0 ? APP_FLASH_SLOT1 : APP_FLASH_SLOT0;
    memset(&next_record, 0, sizeof(next_record));
    next_record.magic = STORAGE_MAGIC;
    next_record.version = STORAGE_VERSION;
    next_record.generation = generation + 1;
    next_record.data = *snapshot;
    next_record.crc = record_crc(&next_record);
    next_record.committed = 0xFFFFFFFFu;
    FLASH_EraseInitTypeDef erase = {
        .TypeErase = FLASH_TYPEERASE_PAGES, .PageAddress = target, .NbPages = 1};
    uint32_t error;
    bool ok = HAL_FLASH_Unlock() == HAL_OK;
    if (ok)
        ok = HAL_FLASHEx_Erase(&erase, &error) == HAL_OK;
    const uint8_t *bytes = (const uint8_t *)&next_record;
    for (unsigned i = 0; ok && i < offsetof(Record, committed); i += 2) {
        uint16_t half = (uint16_t)(bytes[i] | ((uint16_t)bytes[i + 1] << 8));
        ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, target + i, half) == HAL_OK;
    }
    if (ok)
        ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, target + offsetof(Record, committed),
                               0) == HAL_OK;
    if (ok)
        ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, target + offsetof(Record, committed) + 2,
                               0) == HAL_OK;
    (void)HAL_FLASH_Lock();
    if (ok)
        ok = valid((const Record *)(uintptr_t)target);
    if (ok) {
        active_address = target;
        ++generation;
    }
    return ok;
}
