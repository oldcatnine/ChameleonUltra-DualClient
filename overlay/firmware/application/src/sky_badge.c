#include "sky_badge.h"

#include <string.h>

static uint16_t read_u16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] << 8) | bytes[1];
}

static uint32_t read_u32(const uint8_t *bytes)
{
    return ((uint32_t)read_u16(bytes) << 16) | read_u16(bytes + 2);
}

static void write_u16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = value >> 8;
    bytes[1] = value;
}

static void write_u32(uint8_t *bytes, uint32_t value)
{
    write_u16(bytes, value >> 16);
    write_u16(bytes + 2, value);
}

uint16_t sky_badge_encode_uri(const uint8_t *url, uint8_t length, uint8_t *out,
                              uint16_t capacity)
{
    uint8_t prefix;
    uint8_t skip;
    if (length > 8 && memcmp(url, "https://", 8) == 0) {
        prefix = 4;
        skip = 8;
    } else if (length > 7 && memcmp(url, "http://", 7) == 0) {
        prefix = 3;
        skip = 7;
    } else {
        return 0;
    }
    const uint8_t suffix_length = length - skip;
    if (capacity < 8u + suffix_length) return 0;
    out[0] = 3;                       // Type 2 NDEF Message TLV
    out[1] = 5 + suffix_length;
    out[2] = 0xd1;                    // Single short NFC Forum Well Known record
    out[3] = 1;
    out[4] = 1 + suffix_length;
    out[5] = 'U';
    out[6] = prefix;
    memcpy(out + 7, url + skip, suffix_length);
    out[7 + suffix_length] = 0xfe;    // Terminator TLV
    return 8 + suffix_length;
}

static uint16_t active_record(const sky_badge_library_t *library)
{
    return library->current ? library->current() : UINT16_MAX;
}

static void load_next(const sky_badge_library_t *library, uint8_t direction,
                      sky_badge_reply_t *reply)
{
    if (!library->load) {
        reply->status = STATUS_NOT_IMPLEMENTED;
        return;
    }
    const uint16_t active = active_record(library);
    const bool next = direction == 1;
    uint16_t ranks[SKY_BADGE_CAPACITY];
    for (uint16_t index = 0; index < SKY_BADGE_CAPACITY; ++index) {
        sky_badge_record_t badge;
        if (!library->read(index, &badge)) {
            reply->status = STATUS_FLASH_READ_FAIL;
            return;
        }
        ranks[index] = badge.used ? badge.order * SKY_BADGE_CAPACITY + index : UINT16_MAX;
    }
    const int current = active < SKY_BADGE_CAPACITY && ranks[active] != UINT16_MAX
                        ? (int)ranks[active] : (next ? -1 : UINT16_MAX);
    uint16_t target = UINT16_MAX;
    int best_distance = UINT16_MAX;
    for (uint16_t index = 0; index < SKY_BADGE_CAPACITY; ++index) {
        if (ranks[index] == UINT16_MAX) continue;
        int distance = next ? (int)ranks[index] - current : current - (int)ranks[index];
        if (distance <= 0) distance += 256 * SKY_BADGE_CAPACITY;
        if (distance < best_distance || target == UINT16_MAX) {
            best_distance = distance;
            target = index;
        }
    }
    if (target == UINT16_MAX) {
        reply->status = STATUS_NOT_IMPLEMENTED;
        return;
    }
    sky_badge_record_t badge;
    if (!library->read(target, &badge)) {
        reply->status = STATUS_FLASH_READ_FAIL;
        return;
    }
    reply->status = library->load(target, &badge);
    if (reply->status == STATUS_SUCCESS) {
        write_u16(reply->data, target);
        write_u32(reply->data + 2, badge.count);
        reply->length = 6;
    }
}

static void order_records(const sky_badge_library_t *library, const uint8_t *data,
                          uint16_t length, sky_badge_reply_t *reply)
{
    if (!library->order) {
        reply->status = STATUS_NOT_IMPLEMENTED;
        return;
    }
    if (length == 0 || data[0] > SKY_BADGE_CAPACITY || length != 1u + 3u * data[0]) return;
    const uint8_t count = data[0];
    sky_badge_order_t changes[SKY_BADGE_CAPACITY];
    uint8_t seen = 0;
    for (uint8_t i = 0; i < count; ++i) {
        const uint8_t *entry = data + 1 + i * 3;
        const uint16_t index = read_u16(entry);
        if (index >= SKY_BADGE_CAPACITY || (seen & (1u << index))) return;
        seen |= 1u << index;
        sky_badge_record_t badge;
        if (!library->read(index, &badge)) {
            reply->status = STATUS_FLASH_READ_FAIL;
            return;
        }
        if (!badge.used) {
            reply->status = STATUS_NOT_IMPLEMENTED;
            return;
        }
        changes[i] = (sky_badge_order_t){.index = index, .order = entry[2]};
    }
    if (count && !library->order(changes, count)) {
        reply->status = STATUS_FLASH_WRITE_FAIL;
        return;
    }
    reply->status = STATUS_SUCCESS;
    reply->data[0] = count;
    reply->length = 1;
}

static void describe_library(const sky_badge_library_t *library, uint16_t command,
                             sky_badge_reply_t *reply)
{
    uint16_t used = 0;
    uint8_t bitmap = 0;
    for (uint16_t index = 0; index < SKY_BADGE_CAPACITY; ++index) {
        sky_badge_record_t record;
        if (!library->read(index, &record)) {
            reply->status = STATUS_FLASH_READ_FAIL;
            return;
        }
        if (record.used) {
            ++used;
            bitmap |= 1u << index;
        }
    }
    write_u16(reply->data, SKY_BADGE_CAPACITY);
    write_u16(reply->data + 2, used);
    if (command == 9107) {
        reply->data[4] = 1;
        reply->data[5] = bitmap;
    } else {
        write_u16(reply->data + 4, active_record(library));
    }
    reply->length = 6;
    reply->status = STATUS_SUCCESS;
}

static bool set_record(sky_badge_record_t *record, uint16_t index,
                       const uint8_t *data, uint16_t length)
{
    if (length < 14) {
        return false;
    }
    const uint8_t name_length = data[12];
    const uint8_t url_length = data[13];
    const uint16_t end = 14u + name_length + url_length;
    if (name_length > SKY_BADGE_NAME_MAX || length < end || length > end + 1) {
        return false;
    }
    const uint8_t flags = length == end ? 0 : data[end];
    const uint8_t *url = data + 14 + name_length;
    const bool http = url_length > 7 && memcmp(url, "http://", 7) == 0;
    const bool https = url_length > 8 && memcmp(url, "https://", 8) == 0;
    if (flags > 2 || (!http && !https)) {
        return false;
    }
    const bool same_badge = record->used && memcmp(record->uid, data + 2, 7) == 0
                            && record->url_length == url_length
                            && memcmp(record->url, url, url_length) == 0;
    const uint32_t count = flags == 1 || (flags == 0 && same_badge) ? record->count : 0;
    const uint8_t order = record->used ? record->order : index;
    memset(record, 0, sizeof(*record));
    record->used = true;
    record->order = order;
    record->count = count;
    record->channel = data[9];
    record->account = data[10];
    record->category = data[11];
    record->name_length = name_length;
    record->url_length = url_length;
    memcpy(record->uid, data + 2, sizeof(record->uid));
    memcpy(record->name, data + 14, name_length);
    memcpy(record->url, url, url_length);
    return true;
}

static void describe_record(uint16_t command, uint16_t index,
                            const sky_badge_record_t *record, sky_badge_reply_t *reply)
{
    uint8_t *out = reply->data;
    if (command == 9003) {
        write_u16(out, index);
        out[2] = record->used;
        out[3] = record->channel;
        out[4] = record->account;
        out[5] = record->category;
        out[6] = record->name_length;
        out[7] = record->order;
        write_u32(out + 8, record->count);
        memcpy(out + 12, record->uid, 7);
        memcpy(out + 19, record->name, record->name_length);
        reply->length = 19 + record->name_length;
        return;
    }
    out[0] = record->used;
    memcpy(out + 1, record->uid, 7);
    out[8] = record->channel;
    out[9] = record->account;
    out[10] = record->category;
    out[11] = record->name_length;
    out[12] = record->url_length;
    write_u32(out + 13, record->count);
    memcpy(out + 17, record->name, record->name_length);
    memcpy(out + 17 + record->name_length, record->url, record->url_length);
    reply->length = 17 + record->name_length + record->url_length;
}

void sky_badge_command(const sky_badge_library_t *library, uint16_t command,
                       const uint8_t *data, uint16_t length, sky_badge_reply_t *reply)
{
    reply->status = STATUS_PAR_ERR;
    reply->length = 0;
    switch (command) {
        case 9000:
        case 9107:
            if (length == 0) {
                describe_library(library, command, reply);
            }
            return;
        case 9005:
            if (length == 0) {
                reply->status = library->clear && library->clear()
                                ? STATUS_SUCCESS : STATUS_FLASH_WRITE_FAIL;
                if (reply->status == STATUS_SUCCESS && library->unload) library->unload();
            }
            return;
        case 9010:
            if (length == 0) {
                write_u16(reply->data, active_record(library));
                reply->length = 2;
                reply->status = STATUS_SUCCESS;
            }
            return;
        case 9108:
            if (length == 1 && (data[0] == 1 || data[0] == 255)) {
                load_next(library, data[0], reply);
            }
            return;
        case 9104:
            order_records(library, data, length, reply);
            return;
        case 9011:
            if (length == 0) {
                // Mutations are already committed before a success reply.
                reply->status = STATUS_SUCCESS;
            }
            return;
        default:
            break;
    }

    if (length < 2) {
        return;
    }
    const uint16_t index = read_u16(data);
    if (index >= SKY_BADGE_CAPACITY) {
        return;
    }
    sky_badge_record_t record;
    if (!library->read(index, &record)) {
        reply->status = STATUS_FLASH_READ_FAIL;
        return;
    }
    if (!record.used && command != 9001 && command != 9003 && command != 9004) {
        reply->status = STATUS_NOT_IMPLEMENTED;
        return;
    }
    switch (command) {
        case 9001:
            if (!set_record(&record, index, data, length)) return;
            break;
        case 9002:
        case 9003:
            if (length != 2) return;
            describe_record(command, index, &record, reply);
            reply->status = STATUS_SUCCESS;
            return;
        case 9004:
            if (length != 2) return;
            memset(&record, 0, sizeof(record));
            break;
        case 9006:
            if (length != 2) return;
            reply->status = library->load ? library->load(index, &record) : STATUS_NOT_IMPLEMENTED;
            return;
        case 9007:
            if (length != 2) return;
            write_u32(reply->data, record.count);
            reply->length = 4;
            reply->status = STATUS_SUCCESS;
            return;
        case 9008:
            if (length != 6) return;
            record.count = read_u32(data + 2);
            break;
        case 9009:
            if (length != 2) return;
            record.count = 0;
            break;
        case 9012:
            if (length != 5) return;
            record.channel = data[2];
            record.account = data[3];
            record.category = data[4];
            break;
        case 9102:
            if (length != 3) return;
            record.order = data[2];
            break;
        default:
            reply->status = STATUS_NOT_IMPLEMENTED;
            return;
    }
    reply->status = library->write(index, &record) ? STATUS_SUCCESS : STATUS_FLASH_WRITE_FAIL;
    if (reply->status == STATUS_SUCCESS && (command == 9001 || command == 9004)
        && library->unload && active_record(library) == index) {
        library->unload();
    }
}
