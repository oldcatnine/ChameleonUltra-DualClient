#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "sky_labels.h"

static sky_labels_t stored;
static bool busy;
static bool write_fails;

static bool save(const sky_labels_t *labels)
{
    if (write_fails) return false;
    stored = *labels;
    return true;
}

static bool referenced(uint8_t kind, uint8_t index)
{
    return busy && kind == 0 && index == 1;
}

int main(void)
{
    sky_labels_t labels = {0};
    sky_badge_reply_t reply;
    const uint8_t account[] = {0};
    const uint8_t name[] = {0, 3, 'o', 'n', 'e'};
    sky_labels_command(&labels, save, referenced, 9015, name, sizeof(name), &reply);
    assert(reply.status == STATUS_SUCCESS && reply.length == 1 && reply.data[0] == 1);
    assert(labels.revision == 1 && stored.revision == 1);
    sky_labels_command(&labels, save, referenced, 9015, name, sizeof(name), &reply);
    assert(reply.status == STATUS_SUCCESS && reply.data[0] == 1 && labels.revision == 1);

    sky_labels_command(&labels, save, referenced, 9106, account, sizeof(account), &reply);
    const uint8_t expected[] = {1, 1, 1, 3, 'o', 'n', 'e'};
    assert(reply.length == sizeof(expected) && memcmp(reply.data, expected, sizeof(expected)) == 0);

    const uint8_t index[] = {0, 1};
    busy = true;
    sky_labels_command(&labels, save, referenced, 9016, index, sizeof(index), &reply);
    assert(reply.status == 0x90 && labels.revision == 1);
    busy = false;
    write_fails = true;
    sky_labels_command(&labels, save, referenced, 9016, index, sizeof(index), &reply);
    assert(reply.status == STATUS_FLASH_WRITE_FAIL && labels.slots[0][1].length == 3);
    write_fails = false;
    sky_labels_command(&labels, save, referenced, 9016, index, sizeof(index), &reply);
    assert(reply.status == STATUS_SUCCESS && stored.slots[0][1].length == 0);
    puts("SkyBadge label tests passed");
}
