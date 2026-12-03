#include "sky_labels.h"

#include <string.h>

#define SKY_LABEL_IN_USE 0x90u

static void list_labels(const sky_label_t *slots, bool with_order, sky_badge_reply_t *reply)
{
    uint8_t count = 0;
    uint16_t offset = 1;
    for (uint8_t index = 1; index < SKY_LABEL_CAPACITY; ++index) {
        const sky_label_t *label = &slots[index];
        if (label->length == 0) continue;
        if (offset + 2u + with_order + label->length > sizeof(reply->data)) break;
        reply->data[offset++] = index;
        if (with_order) reply->data[offset++] = label->order;
        reply->data[offset++] = label->length;
        memcpy(reply->data + offset, label->name, label->length);
        offset += label->length;
        ++count;
    }
    reply->data[0] = count;
    reply->length = offset;
    reply->status = STATUS_SUCCESS;
}

static bool label_same_name(const sky_label_t *label, const uint8_t *name, uint8_t length)
{
    return label->length == length && memcmp(label->name, name, length) == 0;
}

static void save_change(sky_labels_t *labels, sky_labels_t *pending,
                        bool (*save)(const sky_labels_t *), sky_badge_reply_t *reply)
{
    ++pending->revision;
    if (!save(pending)) {
        reply->status = STATUS_FLASH_WRITE_FAIL;
        reply->length = 0;
        return;
    }
    *labels = *pending;
    reply->status = STATUS_SUCCESS;
}

void sky_labels_command(sky_labels_t *labels, bool (*save)(const sky_labels_t *),
                        bool (*referenced)(uint8_t, uint8_t), uint16_t command,
                        const uint8_t *data, uint16_t length, sky_badge_reply_t *reply)
{
    static sky_labels_t pending;
    reply->length = 0;
    reply->status = STATUS_PAR_ERR;
    if (command == 9024) {
        if (length != 0) return;
        for (unsigned i = 0; i < 4; ++i) {
            reply->data[i] = labels->revision >> (24 - i * 8);
        }
        reply->length = 4;
        reply->status = STATUS_SUCCESS;
        return;
    }
    if (length == 0 || data[0] >= SKY_LABEL_KINDS) return;
    const uint8_t kind = data[0];
    const sky_label_t *slots = labels->slots[kind];
    if (command == 9017 || command == 9106) {
        if (length == 1) list_labels(slots, command == 9106, reply);
        return;
    }
    if (length < 2) return;
    uint8_t index = data[1];
    if (command == 9013) {
        if (length != 2 || index >= SKY_LABEL_CAPACITY) return;
        if (slots[index].length == 0) {
            reply->status = STATUS_NOT_IMPLEMENTED;
            return;
        }
        reply->data[0] = 1;
        reply->data[1] = slots[index].length;
        memcpy(reply->data + 2, slots[index].name, slots[index].length);
        reply->length = 2 + slots[index].length;
        reply->status = STATUS_SUCCESS;
        return;
    }

    pending = *labels;
    sky_label_t *changes = pending.slots[kind];
    switch (command) {
        case 9014:
        case 9015: {
            const uint8_t header = command == 9014 ? 3 : 2;
            if (length < header) return;
            const uint8_t name_length = data[header - 1];
            if (name_length == 0 || name_length > SKY_LABEL_NAME_MAX || length != header + name_length) return;
            if (command == 9015) {
                index = 0;
                for (uint8_t candidate = 1; candidate < SKY_LABEL_CAPACITY; ++candidate) {
                    if (label_same_name(&slots[candidate], data + header, name_length)) {
                        reply->data[0] = candidate;
                        reply->length = 1;
                        reply->status = STATUS_SUCCESS;
                        return;
                    }
                    if (index == 0 && slots[candidate].length == 0) index = candidate;
                }
                if (index == 0) {
                    reply->status = STATUS_MEM_ERR;
                    return;
                }
                changes[index].order = index;
                reply->data[0] = index;
                reply->length = 1;
            } else if (index == 0 || index >= SKY_LABEL_CAPACITY || slots[index].length == 0) {
                return;
            }
            changes[index].length = name_length;
            memset(changes[index].name, 0, sizeof(changes[index].name));
            memcpy(changes[index].name, data + header, name_length);
            break;
        }
        case 9016:
            if (length != 2 || index == 0 || index >= SKY_LABEL_CAPACITY) return;
            if (referenced(kind, index)) {
                reply->status = SKY_LABEL_IN_USE;
                return;
            }
            memset(&changes[index], 0, sizeof(changes[index]));
            break;
        case 9105: {
            const uint8_t count = index;
            if (count > SKY_LABEL_CAPACITY || length != 2u + 2u * count) return;
            for (uint8_t i = 0; i < count; ++i) {
                index = data[2 + i * 2];
                if (index >= SKY_LABEL_CAPACITY || (index != 0 && slots[index].length == 0)) return;
                changes[index].order = data[3 + i * 2];
            }
            reply->data[0] = count;
            reply->length = 1;
            break;
        }
        default:
            reply->status = STATUS_NOT_IMPLEMENTED;
            return;
    }
    save_change(labels, &pending, save, reply);
}
