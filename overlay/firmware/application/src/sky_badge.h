#ifndef CHAMELEON_SKY_BADGE_H
#define CHAMELEON_SKY_BADGE_H

#include <stdbool.h>
#include <stdint.h>

#include "app_status.h"

enum {
    SKY_BADGE_CAPACITY = 8,
    SKY_BADGE_NAME_MAX = 64,
    SKY_BADGE_URL_MAX = 255,
    SKY_BADGE_REPLY_MAX = 512,
};

typedef struct {
    uint32_t count;
    uint8_t used;
    uint8_t uid[7];
    uint8_t channel;
    uint8_t account;
    uint8_t category;
    uint8_t order;
    uint8_t name_length;
    uint8_t url_length;
    uint8_t name[SKY_BADGE_NAME_MAX];
    uint8_t url[SKY_BADGE_URL_MAX];
} sky_badge_record_t;

typedef struct {
    uint16_t index;
    uint8_t order;
} sky_badge_order_t;

typedef struct {
    bool (*read)(uint16_t index, sky_badge_record_t *record);
    bool (*write)(uint16_t index, const sky_badge_record_t *record);
    bool (*clear)(void);
    uint16_t (*load)(uint16_t index, const sky_badge_record_t *record);
    uint16_t (*current)(void);
    void (*unload)(void);
    bool (*order)(const sky_badge_order_t *changes, uint8_t count);
} sky_badge_library_t;

typedef struct {
    uint16_t status;
    uint16_t length;
    uint8_t data[SKY_BADGE_REPLY_MAX];
} sky_badge_reply_t;

void sky_badge_command(const sky_badge_library_t *library, uint16_t command,
                       const uint8_t *data, uint16_t length, sky_badge_reply_t *reply);
uint16_t sky_badge_encode_uri(const uint8_t *url, uint8_t length, uint8_t *out,
                              uint16_t capacity);

#endif
