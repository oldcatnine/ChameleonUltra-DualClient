#ifndef CHAMELEON_SKY_BADGE_FIRMWARE_H
#define CHAMELEON_SKY_BADGE_FIRMWARE_H

#include "dataframe.h"

#if defined(PROJECT_CHAMELEON_ULTRA)
data_frame_tx_t *sky_badge_firmware_command(uint16_t cmd, uint16_t status,
                                           uint16_t length, uint8_t *data);
data_frame_tx_t *sky_label_firmware_command(uint16_t cmd, uint16_t status,
                                           uint16_t length, uint8_t *data);
data_frame_tx_t *sky_badge_get_device_info(uint16_t cmd, uint16_t status,
                                          uint16_t length, uint8_t *data);
void sky_badge_firmware_unload(void);
#endif

#endif
