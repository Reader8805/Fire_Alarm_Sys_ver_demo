#include "fd_cellular.h"
#include "fd_uart.h"
#include "fd_clock.h"
#include <string.h>
#include <stdio.h>
typedef enum {
    C_AT,
    C_POWER_LOW,
    C_BOOT_WAIT,
    C_ECHO,
    C_SIM,
    C_REG,
    C_SMS_MODE,
    C_CLOCK,
    C_IDLE,
    C_APN,
    C_DISC,
    C_RELEASE,
    C_STOP,
    C_START,
    C_ACQUIRE,
    C_CONNECT,
    C_TOPIC_PROMPT,
    C_TOPIC_DATA,
    C_BODY_PROMPT,
    C_BODY_DATA,
    C_PUBLISH,
    C_SMS_PROMPT,
    C_SMS_BODY,
    C_BACKOFF
} Phase;
static CellDiagnostics diag;
static Phase phase;
static bool waiting, special_ok, terminal_ok, prompt, telemetry, request_sync;
static int result;
static bool telemetry_batch;
static unsigned telemetry_page;
static uint32_t next_publish;
static uint32_t sent_at, timeout, due, last_clock, last_network, sms_pending, sms_current, sms_last;
static uint8_t sms_retries, at_retries;
static char line[256], cmd[384], body[4096], sms[160];
static size_t used, body_size;
static bool dropping;
static const char *expected;
static bool at(const char *command, const char *async, uint32_t ms, uint32_t now) {
    if (!FdUart_Idle(FD_UART_MODEM))
        return false;
    size_t n = strlen(command);
    if (!FdUart_Write(FD_UART_MODEM, command, n))
        return false;
    waiting = true;
    special_ok = false;
    terminal_ok = false;
    result = 0;
    prompt = false;
    expected = async;
    sent_at = now;
    timeout = ms;
    return true;
}
static bool raw(const char *data, size_t size, const char *async, uint32_t ms, uint32_t now) {
    if (!FdUart_Idle(FD_UART_MODEM) || !FdUart_Write(FD_UART_MODEM, data, size))
        return false;
    waiting = true;
    special_ok = false;
    terminal_ok = false;
    result = 0;
    expected = async;
    prompt = false;
    sent_at = now;
    timeout = ms;
    return true;
}
static void on_line(const char *s) {
    if (strstr(s, "+CMQTTCONNLOST:")) {
        diag.mqtt_connected = false;
        if (waiting)
            result = -1;
    }
    if (!waiting)
        return;
    if (result < 0)
        return;
    if (!strcmp(s, "ERROR") || !strncmp(s, "+CME ERROR:", 11) || !strncmp(s, "+CMS ERROR:", 11)) {
        result = -1;
        return;
    }
    if (!strcmp(s, "OK"))
        terminal_ok = true;
    if (expected && !strcmp(expected, ">"))
        return;
    if (expected && strstr(s, expected)) {
        if (phase == C_START || phase == C_CONNECT || phase == C_PUBLISH) {
            int client = 0, code = -1;
            if (phase == C_START) {
                if (sscanf(s, "+CMQTTSTART: %d", &code) != 1)
                    return;
            } else if (phase == C_CONNECT) {
                if (sscanf(s, "+CMQTTCONNECT: %d,%d", &client, &code) != 2)
                    return;
            } else if (sscanf(s, "+CMQTTPUB: %d,%d", &client, &code) != 2)
                return;
            if (client != 0 || code != 0) {
                result = -1;
                return;
            }
        }
        if (phase == C_REG) {
            unsigned mode, state;
            if (sscanf(s, "+CEREG: %u,%u", &mode, &state) != 2 || (state != 1 && state != 5)) {
                result = -1;
                return;
            }
        }
        if (phase == C_CLOCK)
            (void)Clock_SetNetwork(s);
        special_ok = true;
    }
    if (terminal_ok && (!expected || special_ok))
        result = 1;
}
static void rx_task(void) {
    uint8_t b;
    unsigned budget = 512;
    while (budget-- && FdUart_Read(FD_UART_MODEM, &b)) {
        if (b == '>' && waiting && expected && !strcmp(expected, ">")) {
            prompt = true;
            result = 1;
            continue;
        }
        if (b == '\r')
            continue;
        if (b == '\n') {
            if (!dropping && used) {
                line[used] = 0;
                on_line(line);
            }
            used = 0;
            dropping = false;
            continue;
        }
        if (used < sizeof(line) - 1 && !dropping)
            line[used++] = (char)b;
        else {
            if (!dropping)
                ++diag.line_overflow;
            dropping = true;
        }
    }
}
void Cell_Init(uint32_t now) {
    memset(&diag, 0, sizeof(diag));
    phase = C_AT;
    waiting = false;
    due = now + 1000;
    diag.configured = APP_MQTT_HOST[0] && APP_MQTT_TOKEN[0];
    HAL_GPIO_WritePin(A7670C_PWK_GPIO_Port, A7670C_PWK_Pin, GPIO_PIN_SET);
    telemetry = true;
    telemetry_batch = false;
    telemetry_page = 0;
    next_publish = now;
    request_sync = true;
}
const CellDiagnostics *Cell_Diagnostics(void) {
    return &diag;
}
void Cell_QueueFault(uint8_t id) {
    if (id >= 1 && id <= APP_NODE_COUNT)
        sms_pending |= 1u << (id - 1u);
}
void Cell_RequestTelemetry(void) {
    telemetry = true;
}
static void fail(uint32_t now) {
    ++diag.failures;
    if (phase >= C_TOPIC_PROMPT && phase <= C_PUBLISH) {
        telemetry = true;
        telemetry_batch = false;
    }
    if (phase == C_AT && at_retries++ < 2) {
        phase = C_POWER_LOW;
        HAL_GPIO_WritePin(A7670C_PWK_GPIO_Port, A7670C_PWK_Pin, GPIO_PIN_RESET);
        due = now + 200;
        return;
    }
    if (phase == C_SMS_PROMPT || phase == C_SMS_BODY) {
        /* Escape text entry on timeout; cap retries to avoid unbounded SMS charges. */
        const uint8_t escape = 0x1B;
        (void)FdUart_Write(FD_UART_MODEM, &escape, 1);
        if (++sms_retries >= 3) {
            sms_pending &= ~sms_current;
            sms_retries = 0;
        }
        sms_last = now;
    }
    diag.registered = false;
    diag.mqtt_connected = false;
    phase = C_BACKOFF;
    due = now + 30000;
}
static void complete(uint32_t now) {
    switch (phase) {
    case C_AT:
        at_retries = 0;
        phase = C_ECHO;
        break;
    case C_ECHO:
        phase = C_SIM;
        break;
    case C_SIM:
        phase = C_REG;
        break;
    case C_REG:
        diag.registered = true;
        last_network = now;
        phase = C_SMS_MODE;
        break;
    case C_SMS_MODE:
        phase = C_CLOCK;
        break;
    case C_CLOCK:
        last_clock = now;
        request_sync = false;
        phase = C_IDLE;
        break;
    case C_APN:
        phase = C_DISC;
        break;
    case C_DISC:
        phase = C_RELEASE;
        break;
    case C_RELEASE:
        phase = C_STOP;
        break;
    case C_STOP:
        phase = C_START;
        break;
    case C_START:
        phase = C_ACQUIRE;
        break;
    case C_ACQUIRE:
        phase = C_CONNECT;
        break;
    case C_CONNECT:
        diag.mqtt_connected = true;
        phase = C_IDLE;
        break;
    case C_TOPIC_PROMPT:
        phase = C_TOPIC_DATA;
        break;
    case C_TOPIC_DATA:
        phase = C_BODY_PROMPT;
        break;
    case C_BODY_PROMPT:
        phase = C_BODY_DATA;
        break;
    case C_BODY_DATA:
        phase = C_PUBLISH;
        break;
    case C_PUBLISH:
        ++telemetry_page;
        if (telemetry_page >= 6)
            telemetry_batch = false;
        ++diag.published;
        phase = C_IDLE;
        break;
    case C_SMS_PROMPT:
        phase = C_SMS_BODY;
        break;
    case C_SMS_BODY:
        ++diag.sms_sent;
        sms_pending &= ~sms_current;
        sms_retries = 0;
        sms_last = now;
        phase = C_IDLE;
        break;
    default:
        break;
    }
}
void Cell_Task(uint32_t now, const FdModel *model) {
    rx_task();
    diag.phase = (uint8_t)phase;
    if (waiting) {
        if (!result && (uint32_t)(now - sent_at) > timeout)
            result = -1;
        if (!result)
            return;
        waiting = false;
        /* Cleanup is deliberately idempotent: an inactive client may return ERROR. */
        if (result < 0 && phase >= C_DISC && phase <= C_STOP) {
            complete(now);
        } else if (result < 0 && phase == C_CLOCK) {
            last_clock = now;
            request_sync = false;
            phase = C_IDLE;
        } else if (result < 0) {
            fail(now);
            return;
        } else
            complete(now);
    }
    if ((int32_t)(now - due) < 0)
        return;
    if (phase == C_POWER_LOW) {
        HAL_GPIO_WritePin(A7670C_PWK_GPIO_Port, A7670C_PWK_Pin, GPIO_PIN_SET);
        phase = C_BOOT_WAIT;
        due = now + 12000;
        return;
    }
    if (phase == C_BOOT_WAIT || phase == C_BACKOFF)
        phase = C_AT;
    if (phase == C_IDLE) {
        if (sms_pending && (!sms_last || (uint32_t)(now - sms_last) >= 60000u)) {
            sms_current = sms_pending & (0u - sms_pending);
            unsigned id = 1;
            while (!(sms_current & (1u << (id - 1))))
                ++id;
            const FdNode *n = &model->nodes[id - 1];
            (void)snprintf(sms, sizeof(sms), "CANH BAO LOI: thiet bi %u, status=%u, offline=%u.",
                           id, n->status, n->offline ? 1 : 0);
            phase = C_SMS_PROMPT;
        } else if ((uint32_t)(now - last_network) > 60000u)
            phase = C_REG;
        else if (request_sync || (uint32_t)(now - last_clock) > 21600000u)
            phase = C_CLOCK;
        else if (diag.configured && !diag.mqtt_connected)
            phase = C_APN;
        else if (diag.mqtt_connected && (telemetry || telemetry_batch) &&
                 (int32_t)(now - next_publish) >= 0) {
            if (!telemetry_batch) {
                telemetry_page = 0;
                telemetry = false;
                telemetry_batch = true;
            }
            body_size = 0;
            while (telemetry_page < 6 && !body_size) {
                body_size = FD_TelemetryPage(model, telemetry_page, body, sizeof(body));
                if (!body_size)
                    ++telemetry_page;
            }
            if (!body_size) {
                telemetry_batch = false;
                return;
            }
            next_publish = now + 5000u; /* Limit ALL requests, including repeated PB9 presses. */
            phase = C_TOPIC_PROMPT;
        } else
            return;
    }
    switch (phase) {
    case C_AT:
        (void)at("AT\r\n", NULL, 1000, now);
        break;
    case C_ECHO:
        (void)at("ATE0\r\n", NULL, 1000, now);
        break;
    case C_SIM:
        (void)at("AT+CPIN?\r\n", "+CPIN: READY", 2000, now);
        break;
    case C_REG:
        (void)at("AT+CEREG?\r\n", "+CEREG:", 2000, now);
        break;
    case C_SMS_MODE:
        (void)at("AT+CMGF=1\r\n", NULL, 1000, now);
        break;
    case C_CLOCK:
        (void)at("AT+CCLK?\r\n", "+CCLK:", 2000, now);
        break;
    case C_APN:
        if (!APP_APN[0]) {
            phase = C_DISC;
            break;
        }
        (void)snprintf(cmd, sizeof(cmd), "AT+CGDCONT=1,\"IP\",\"%s\"\r\n", APP_APN);
        (void)at(cmd, NULL, 3000, now);
        break;
    case C_DISC:
        (void)at("AT+CMQTTDISC=0,60\r\n", NULL, 3000, now);
        break;
    case C_RELEASE:
        (void)at("AT+CMQTTREL=0\r\n", NULL, 3000, now);
        break;
    case C_STOP:
        (void)at("AT+CMQTTSTOP\r\n", "+CMQTTSTOP:", 12000, now);
        break;
    case C_START:
        (void)at("AT+CMQTTSTART\r\n", "+CMQTTSTART:", 15000, now);
        break;
    case C_ACQUIRE:
        (void)snprintf(cmd, sizeof(cmd), "AT+CMQTTACCQ=0,\"%s\",0\r\n", APP_MQTT_CLIENT);
        (void)at(cmd, NULL, 3000, now);
        break;
    case C_CONNECT:
        (void)snprintf(cmd, sizeof(cmd), "AT+CMQTTCONNECT=0,\"tcp://%s:%u\",60,1,\"%s\"\r\n",
                       APP_MQTT_HOST, APP_MQTT_PORT, APP_MQTT_TOKEN);
        (void)at(cmd, "+CMQTTCONNECT:", 60000, now);
        break;
    case C_TOPIC_PROMPT:
        (void)snprintf(cmd, sizeof(cmd), "AT+CMQTTTOPIC=0,%u\r\n",
                       (unsigned)strlen(APP_MQTT_TOPIC));
        (void)at(cmd, ">", 3000, now);
        break;
    case C_TOPIC_DATA:
        (void)raw(APP_MQTT_TOPIC, strlen(APP_MQTT_TOPIC), NULL, 3000, now);
        break;
    case C_BODY_PROMPT:
        (void)snprintf(cmd, sizeof(cmd), "AT+CMQTTPAYLOAD=0,%u\r\n", (unsigned)body_size);
        (void)at(cmd, ">", 3000, now);
        break;
    case C_BODY_DATA:
        (void)raw(body, body_size, NULL, 5000, now);
        break;
    case C_PUBLISH:
        (void)at("AT+CMQTTPUB=0,1,60\r\n", "+CMQTTPUB:", 65000, now);
        break;
    case C_SMS_PROMPT:
        (void)snprintf(cmd, sizeof(cmd), "AT+CMGS=\"%s\"\r\n", APP_SMS_PHONE);
        (void)at(cmd, ">", 3000, now);
        break;
    case C_SMS_BODY: {
        size_t n = strlen(sms);
        memcpy(cmd, sms, n);
        cmd[n++] = 0x1A;
        (void)raw(cmd, n, "+CMGS:", 60000, now);
        break;
    }
    default:
        break;
    }
    (void)prompt;
}
