#include "sky_badge_firmware.h"

#if defined(PROJECT_CHAMELEON_ULTRA)

#include <string.h>

#include "ble_main.h"
#include "fds_util.h"
#include "rfid_main.h"
#include "sky_badge.h"
#include "sky_labels.h"

#define SKY_BADGE_FDS_ID 0x4d21u
#define SKY_BADGE_FDS_KEY 0x0100u
#define SKY_LABEL_FDS_KEY 0x0101u
#define SKY_BADGE_STORAGE_SCHEMA 0x44554331u

typedef struct {
    uint32_t schema;
    sky_badge_record_t records[SKY_BADGE_CAPACITY];
} sky_badge_snapshot_t;

STATIC_ASSERT(sizeof(sky_badge_snapshot_t) % sizeof(uint32_t) == 0);
STATIC_ASSERT(sizeof(sky_badge_snapshot_t) < 4000);

static sky_badge_snapshot_t sky_badge_snapshot = {.schema = SKY_BADGE_STORAGE_SCHEMA};
static sky_badge_snapshot_t sky_badge_pending;
static bool sky_badge_snapshot_loaded;
typedef struct {
    uint32_t schema;
    sky_labels_t library;
} sky_label_snapshot_t;
STATIC_ASSERT(sizeof(sky_label_snapshot_t) % sizeof(uint32_t) == 0);
STATIC_ASSERT(sizeof(sky_label_snapshot_t) < 4000);
static sky_label_snapshot_t sky_label_snapshot = {.schema = SKY_BADGE_STORAGE_SCHEMA};
static sky_label_snapshot_t sky_label_pending;
static bool sky_label_snapshot_loaded;

static bool sky_read_snapshot(uint16_t key, void *snapshot, size_t size, bool *loaded) {
    if (*loaded) {
        return true;
    }
    fds_record_desc_t descriptor;
    fds_find_token_t token = {0};
    ret_code_t result = fds_record_find(SKY_BADGE_FDS_ID, key, &descriptor, &token);
    if (result == FDS_ERR_NOT_FOUND) {
        *loaded = true;
        return true;
    }
    if (result != NRF_SUCCESS) {
        return false;
    }
    fds_flash_record_t record;
    if (fds_record_open(&descriptor, &record) != NRF_SUCCESS) {
        return false;
    }
    bool valid = record.p_header->length_words * sizeof(uint32_t) == size;
    if (valid) {
        memcpy(snapshot, record.p_data, size);
    }
    if (fds_record_close(&descriptor) != NRF_SUCCESS || !valid) {
        return false;
    }
    return true;
}

static bool sky_badge_open_library(void) {
    if (sky_badge_snapshot_loaded) return true;
    if (!sky_read_snapshot(SKY_BADGE_FDS_KEY, &sky_badge_snapshot,
                           sizeof(sky_badge_snapshot), &sky_badge_snapshot_loaded)
        || sky_badge_snapshot.schema != SKY_BADGE_STORAGE_SCHEMA) {
        sky_badge_snapshot_loaded = false;
        return false;
    }
    for (size_t index = 0; index < SKY_BADGE_CAPACITY; ++index) {
        const sky_badge_record_t *badge = &sky_badge_snapshot.records[index];
        if (badge->used > 1 || badge->name_length > SKY_BADGE_NAME_MAX) {
            return false;
        }
    }
    sky_badge_snapshot_loaded = true;
    return true;
}

static bool sky_badge_commit_library(void) {
    if (!fds_write_sync(SKY_BADGE_FDS_ID, SKY_BADGE_FDS_KEY,
                        sizeof(sky_badge_pending), &sky_badge_pending)) {
        return false;
    }
    sky_badge_snapshot = sky_badge_pending;
    return true;
}

static bool sky_badge_read_record(uint16_t index, sky_badge_record_t *record) {
    if (!sky_badge_open_library()) {
        return false;
    }
    *record = sky_badge_snapshot.records[index];
    return true;
}

static bool sky_badge_write_record(uint16_t index, const sky_badge_record_t *record) {
    if (!sky_badge_open_library()) {
        return false;
    }
    if (!memcmp(&sky_badge_snapshot.records[index], record, sizeof(*record))) return true;
    sky_badge_pending = sky_badge_snapshot;
    sky_badge_pending.records[index] = *record;
    return sky_badge_commit_library();
}

static bool sky_label_open_library(void) {
    if (sky_label_snapshot_loaded) return true;
    if (!sky_read_snapshot(SKY_LABEL_FDS_KEY, &sky_label_snapshot,
                           sizeof(sky_label_snapshot), &sky_label_snapshot_loaded)
        || sky_label_snapshot.schema != SKY_BADGE_STORAGE_SCHEMA) {
        sky_label_snapshot_loaded = false;
        return false;
    }
    for (size_t kind = 0; kind < SKY_LABEL_KINDS; ++kind) {
        for (size_t index = 0; index < SKY_LABEL_CAPACITY; ++index) {
            if (sky_label_snapshot.library.slots[kind][index].length > SKY_LABEL_NAME_MAX) {
                sky_label_snapshot_loaded = false;
                return false;
            }
        }
    }
    sky_label_snapshot_loaded = true;
    return true;
}

static bool sky_label_save_library(const sky_labels_t *labels) {
    sky_label_pending.schema = SKY_BADGE_STORAGE_SCHEMA;
    sky_label_pending.library = *labels;
    return fds_write_sync(SKY_BADGE_FDS_ID, SKY_LABEL_FDS_KEY,
                          sizeof(sky_label_pending), &sky_label_pending);
}

static bool sky_label_in_use(uint8_t kind, uint8_t label) {
    // Keep all labels when the library can't be read.
    if (!sky_badge_open_library()) return true;
    for (size_t index = 0; index < SKY_BADGE_CAPACITY; ++index) {
        const sky_badge_record_t *badge = &sky_badge_snapshot.records[index];
        if (badge->used && (kind == 0 ? badge->account : badge->category) == label) return true;
    }
    return false;
}

data_frame_tx_t *sky_label_firmware_command(uint16_t cmd, uint16_t status,
                                                  uint16_t length, uint8_t *data) {
    static sky_badge_reply_t reply;
    if (!sky_label_open_library()) return data_frame_make(cmd, STATUS_FLASH_READ_FAIL, 0, NULL);
    sky_labels_command(&sky_label_snapshot.library, sky_label_save_library,
                       sky_label_in_use, cmd, data, length, &reply);
    return data_frame_make(cmd, reply.status, reply.length, reply.data);
}

static bool sky_badge_clear_library(void) {
    if (!sky_badge_open_library()) {
        return false;
    }
    memset(&sky_badge_pending, 0, sizeof(sky_badge_pending));
    sky_badge_pending.schema = SKY_BADGE_STORAGE_SCHEMA;
    return sky_badge_commit_library();
}

static bool sky_badge_order_library(const sky_badge_order_t *changes, uint8_t count) {
    if (!sky_badge_open_library()) return false;
    sky_badge_pending = sky_badge_snapshot;
    for (uint8_t index = 0; index < count; ++index) {
        sky_badge_pending.records[changes[index].index].order = changes[index].order;
    }
    return sky_badge_commit_library();
}

static uint16_t sky_badge_active_index = UINT16_MAX;

static uint16_t sky_badge_load_record(uint16_t index, const sky_badge_record_t *badge) {
    if (get_device_mode() == DEVICE_MODE_READER || g_is_tag_emulating) {
        return STATUS_DEVICE_MODE_ERROR;
    }
    uint8_t ndef[SKY_BADGE_URL_MAX + 8];
    const uint16_t length = sky_badge_encode_uri(badge->url, badge->url_length, ndef, sizeof(ndef));
    if (!length || !tag_emulation_use_ndef(badge->uid, ndef, length)) {
        return STATUS_CMD_ERR;
    }
    sky_badge_active_index = index;
    return STATUS_SUCCESS;
}

static uint16_t sky_badge_current_record(void) {
    return tag_emulation_using_ndef() ? sky_badge_active_index : UINT16_MAX;
}

static void sky_badge_unload_record(void) {
    tag_emulation_end_ndef();
    sky_badge_active_index = UINT16_MAX;
}

data_frame_tx_t *sky_badge_firmware_command(uint16_t cmd, uint16_t status,
                                                  uint16_t length, uint8_t *data) {
    static const sky_badge_library_t library = {
        .read = sky_badge_read_record,
        .write = sky_badge_write_record,
        .clear = sky_badge_clear_library,
        .load = sky_badge_load_record,
        .current = sky_badge_current_record,
        .unload = sky_badge_unload_record,
        .order = sky_badge_order_library,
    };
    static sky_badge_reply_t reply;
    sky_badge_command(&library, cmd, data, length, &reply);
    return data_frame_make(cmd, reply.status, reply.length, reply.data);
}

data_frame_tx_t *sky_badge_get_device_info(uint16_t cmd, uint16_t status,
                                                 uint16_t length, uint8_t *data) {
    if (length != 0) return data_frame_make(cmd, STATUS_PAR_ERR, 0, NULL);
    if (!sky_badge_open_library()) return data_frame_make(cmd, STATUS_FLASH_READ_FAIL, 0, NULL);
    struct {
        uint8_t model, version_major, version_minor;
        uint16_t address_high;
        uint32_t address_low, chip_high, chip_low;
        uint16_t voltage;
        uint8_t battery, active_slot, enabled_hf;
        uint16_t capacity, used, current;
        uint32_t current_count;
    } PACKED info = {
        .model = hw_get_device_type(),
        .version_major = APP_FW_VER_MAJOR,
        .version_minor = APP_FW_VER_MINOR,
        .address_high = U16HTONS(NRF_FICR->DEVICEADDR[1] | 0xc000),
        .address_low = U32HTONL(NRF_FICR->DEVICEADDR[0]),
        .chip_high = U32HTONL(NRF_FICR->DEVICEID[1]),
        .chip_low = U32HTONL(NRF_FICR->DEVICEID[0]),
        .voltage = U16HTONS(batt_lvl_in_milli_volts),
        .battery = percentage_batt_lvl,
        .active_slot = tag_emulation_get_slot(),
        .capacity = U16HTONS(SKY_BADGE_CAPACITY),
    };
    STATIC_ASSERT(sizeof(info) == 32);
    for (uint8_t slot = 0; slot < TAG_MAX_SLOT_NUM; ++slot) {
        if (is_slot_enabled(slot, TAG_SENSE_HF)) info.enabled_hf |= 1u << slot;
    }
    uint16_t used = 0;
    for (uint16_t index = 0; index < SKY_BADGE_CAPACITY; ++index) {
        if (sky_badge_snapshot.records[index].used) ++used;
    }
    info.used = U16HTONS(used);
    const uint16_t current = sky_badge_current_record();
    info.current = U16HTONS(current);
    if (current < SKY_BADGE_CAPACITY) {
        info.current_count = U32HTONL(sky_badge_snapshot.records[current].count);
    }
    return data_frame_make(cmd, STATUS_SUCCESS, sizeof(info), (uint8_t *)&info);
}

void sky_badge_firmware_unload(void) {
    sky_badge_unload_record();
}

#endif
