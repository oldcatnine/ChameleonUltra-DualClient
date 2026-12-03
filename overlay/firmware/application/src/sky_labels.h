#ifndef CHAMELEON_SKY_LABELS_H
#define CHAMELEON_SKY_LABELS_H

#include "sky_badge.h"

enum {
    SKY_LABEL_KINDS = 2,
    SKY_LABEL_CAPACITY = 32,
    SKY_LABEL_NAME_MAX = 48,
};

typedef struct {
    uint8_t length;
    uint8_t order;
    uint8_t name[SKY_LABEL_NAME_MAX];
} sky_label_t;

typedef struct {
    uint32_t revision;
    sky_label_t slots[SKY_LABEL_KINDS][SKY_LABEL_CAPACITY];
} sky_labels_t;

void sky_labels_command(sky_labels_t *labels, bool (*save)(const sky_labels_t *),
                        bool (*referenced)(uint8_t, uint8_t), uint16_t command,
                        const uint8_t *data, uint16_t length, sky_badge_reply_t *reply);

#endif
