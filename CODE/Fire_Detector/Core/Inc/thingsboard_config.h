/** @file thingsboard_config.h
 * @brief Cau hinh MQTT ThingsBoard. Chi can sua file nay, khong can sua .ioc.
 * Mot ThingsBoard device dai dien gateway va 30 node.
 */
#ifndef THINGSBOARD_CONFIG_H
#define THINGSBOARD_CONFIG_H
/* Optional private overrides; copy thingsboard_local.h.example on a new machine. */
#if defined(__has_include)
#if __has_include("thingsboard_local.h")
#include "thingsboard_local.h"
#endif
#endif
/* Host MQTT, KHONG kem http://, tcp:// hoac duong dan.
 * De rong khi chua co server: ZigBee van hoat dong doc lap. */
#ifndef APP_MQTT_HOST
#define APP_MQTT_HOST "mqtt.thingsboard.cloud"
#endif
/* Device access token lay tu ThingsBoard -> Devices -> gateway -> Credentials. */
#ifndef APP_MQTT_TOKEN
#define APP_MQTT_TOKEN ""
#endif
#define APP_MQTT_PORT 1883u
#define APP_MQTT_CLIENT "fire-panel-01"
#define APP_MQTT_TOPIC "v1/devices/me/telemetry"
/* APN cua SIM neu can; de rong de dung PDP profile dang co trong modem. */
#define APP_APN ""
#endif
