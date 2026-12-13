/** @file app_config.h @brief Cau hinh ung dung; khong thay the cau hinh CubeMX. */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H
#include <stdint.h>
#include "thingsboard_config.h"
#define APP_NODE_COUNT 30u
#define APP_LOG_COUNT 64u
/* User confirmed: channel 19 DECIMAL, PANID 0x2026.
 * UART little-endian: channel 13, PAN bytes 26 20. */
#define APP_PAN_ID 0x2026u
#define APP_CHANNEL 19u
#define APP_ZCL_CLUSTER 0xFC08u
#define APP_ZCL_MANUFACTURER 0x2000u
#define APP_ZCL_COMMAND 0x00u
#define APP_JOIN_MS 180000u
#define APP_SENSOR_TIMEOUT_MS 900000u
#define APP_SOUNDER_TIMEOUT_MS 2400000u
#define APP_POLL_MS 30000u
#define APP_TELEMETRY_MS 600000u
#define APP_SMS_PHONE "0913366024"
#define APP_SITE_NAME "E401 / HUST"
/* Chon theo PCB da xac nhan: 0 = so do PDF, 1 = pinout .ioc hien tai.
 * Chi kiem tra mapping, TUYET DOI khong tu doi GPIO mode trong firmware. */
#define APP_BOARD_USES_IOC_MAPPING 0
#define APP_FLASH_SLOT0 0x0807F000u
#define APP_FLASH_SLOT1 0x0807F800u
#define APP_FLASH_PAGE_SIZE 2048u
#endif
