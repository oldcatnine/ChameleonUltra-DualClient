#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "sky_badge.h"

static sky_badge_record_t saved[SKY_BADGE_CAPACITY];
static bool write_fails;
static uint16_t loaded = UINT16_MAX;

static bool read_record(uint16_t index, sky_badge_record_t *record)
{
    *record = saved[index];
    return true;
}

static bool write_record(uint16_t index, const sky_badge_record_t *record)
{
    if (write_fails) {
        return false;
    }
    saved[index] = *record;
    return true;
}

static uint16_t load_record(uint16_t index, const sky_badge_record_t *record)
{
    assert(record->used);
    loaded = index;
    return STATUS_SUCCESS;
}

static uint16_t current_record(void)
{
    return loaded;
}

static void unload_record(void)
{
    loaded = UINT16_MAX;
}

static bool order_records(const sky_badge_order_t *changes, uint8_t count)
{
    if (write_fails) return false;
    for (uint8_t i = 0; i < count; ++i) {
        saved[changes[i].index].order = changes[i].order;
    }
    return true;
}

int main(void)
{
    sky_badge_library_t library = {
        .read = read_record,
        .write = write_record,
        .load = load_record,
        .current = current_record,
        .unload = unload_record,
        .order = order_records,
    };
    sky_badge_reply_t reply;
    sky_badge_command(&library, 9000, NULL, 0, &reply);
    assert(reply.status == STATUS_SUCCESS && reply.length == 6);
    assert(reply.data[1] == SKY_BADGE_CAPACITY);
    assert(reply.data[2] == 0 && reply.data[3] == 0);
    assert(reply.data[4] == 255 && reply.data[5] == 255);

    uint8_t request[] = {
        0, 2, 4, 1, 2, 3, 4, 5, 6, 0, 0, 0, 1, 9,
        'T', 'h', 't', 't', 'p', 's', ':', '/', '/', 'a',
    };
    const uint8_t index[] = {0, 2};
    sky_badge_command(&library, 9001, request, sizeof(request) - 1, &reply);
    assert(reply.status == STATUS_PAR_ERR && !saved[2].used);
    sky_badge_command(&library, 9001, request, sizeof(request), &reply);
    assert(reply.status == STATUS_SUCCESS && saved[2].used);

    sky_badge_command(&library, 9002, index, sizeof(index), &reply);
    assert(reply.status == STATUS_SUCCESS && reply.length == 27);
    assert(reply.data[0] == 1 && reply.data[11] == 1 && reply.data[12] == 9);
    assert(!memcmp(reply.data + 17, "Thttps://a", 10));
    sky_badge_command(&library, 9107, NULL, 0, &reply);
    assert(reply.status == STATUS_SUCCESS && reply.data[3] == 1 && reply.data[5] == 4);
    uint8_t ndef[32];
    const uint8_t expected[] = {3, 6, 0xd1, 1, 2, 0x55, 4, 'a', 0xfe};
    assert(sky_badge_encode_uri(saved[2].url, saved[2].url_length, ndef, sizeof(ndef)) == sizeof(expected));
    assert(!memcmp(ndef, expected, sizeof(expected)));
    sky_badge_command(&library, 9006, index, sizeof(index), &reply);
    assert(reply.status == STATUS_SUCCESS && loaded == 2);
    sky_badge_command(&library, 9010, NULL, 0, &reply);
    assert(reply.status == STATUS_SUCCESS && reply.data[1] == 2);
    const uint8_t invalid_order[] = {2, 0, 2, 7, 0, 3, 1};
    sky_badge_command(&library, 9104, invalid_order, sizeof(invalid_order), &reply);
    assert(reply.status == STATUS_NOT_IMPLEMENTED && saved[2].order == 2);
    const uint8_t valid_order[] = {1, 0, 2, 7};
    sky_badge_command(&library, 9104, valid_order, sizeof(valid_order), &reply);
    assert(reply.status == STATUS_SUCCESS && reply.data[0] == 1 && saved[2].order == 7);

    write_fails = true;
    sky_badge_command(&library, 9004, index, sizeof(index), &reply);
    assert(reply.status == STATUS_FLASH_WRITE_FAIL && saved[2].used && loaded == 2);
    write_fails = false;
    sky_badge_command(&library, 9004, index, sizeof(index), &reply);
    assert(reply.status == STATUS_SUCCESS && !saved[2].used && loaded == UINT16_MAX);
    sky_badge_command(&library, 9002, index, sizeof(index), &reply);
    assert(reply.status == STATUS_NOT_IMPLEMENTED && reply.length == 0);
    puts("SkyBadge protocol tests passed");
}
