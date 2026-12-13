#include "fd_cellular.h"
#include "fd_uart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
GPIO_TypeDef test_gpio[5];
static char rx[8192];
static size_t head, tail;
static uint32_t tick;
static unsigned sms_commands, pub_commands;
static bool fail_publish;
static void response(const char *s) {
    assert(head + strlen(s) < sizeof(rx));
    strcpy(rx + head, s);
    head += strlen(s);
}
bool FdUart_Idle(FdUartId id) {
    (void)id;
    return true;
}
bool FdUart_Read(FdUartId id, uint8_t *b) {
    assert(id == FD_UART_MODEM);
    if (tail == head) {
        head = tail = 0;
        return false;
    }
    *b = (uint8_t)rx[tail++];
    return true;
}
bool FdUart_Write(FdUartId id, const void *data, size_t n) {
    assert(id == FD_UART_MODEM);
    assert(n < 4096);
    char s[4096];
    memcpy(s, data, n);
    s[n] = 0;
    if (!strcmp(s, "AT+CPIN?\r\n"))
        response("\r\n+CPIN: READY\r\nOK\r\n");
    else if (!strcmp(s, "AT+CEREG?\r\n"))
        response("\r\n+CEREG: 0,1\r\nOK\r\n");
    else if (!strcmp(s, "AT+CCLK?\r\n"))
        response("\r\n+CCLK: \"26/11/07,12:00:00+28\"\r\nOK\r\n");
    else if (!strncmp(s, "AT+CMGS=", 8)) {
        ++sms_commands;
        assert(strstr(s, "0913366024"));
        response("\r\n> ");
    } else if (n && s[n - 1] == 0x1A)
        response("\r\n+CMGS: 7\r\nOK\r\n");
    else if (!strcmp(s, "AT+CMQTTSTART\r\n"))
        response("\r\nOK\r\n+CMQTTSTART: 0\r\n");
    else if (!strcmp(s, "AT+CMQTTSTOP\r\n"))
        response("\r\nOK\r\n+CMQTTSTOP: 0\r\n");
    else if (!strncmp(s, "AT+CMQTTCONNECT=", 16))
        response("\r\n+CMQTTCONNECT: 0,0\r\nOK\r\n");
    else if (!strncmp(s, "AT+CMQTTTOPIC=", 14) || !strncmp(s, "AT+CMQTTPAYLOAD=", 16))
        response("\r\n> ");
    else if (!strncmp(s, "AT+CMQTTPUB=", 12)) {
        ++pub_commands;
        response(fail_publish ? "\r\nOK\r\n+CMQTTPUB: 0,7\r\n" : "\r\nOK\r\n+CMQTTPUB: 0,0\r\n");
    } else
        response("\r\nOK\r\n");
    return true;
}
uint32_t HAL_GetTick(void) {
    return tick;
}
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState value) {
    (void)p;
    (void)pin;
    (void)value;
}
static void run(FdModel *m, unsigned ms) {
    for (unsigned i = 0; i < ms; ++i)
        Cell_Task(++tick, m);
}
int main(void) {
    FdModel m;
    FD_Init(&m, NULL, 0);
    Cell_Init(0);
    Cell_QueueFault(1);
    run(&m, 1500);
    assert(Cell_Diagnostics()->configured && Cell_Diagnostics()->registered);
    assert(Cell_Diagnostics()->mqtt_connected);
    assert(Cell_Diagnostics()->sms_sent == 1 && sms_commands == 1);
    assert(Cell_Diagnostics()->published == 1 && pub_commands == 1);
    /* Same fault pending bit is coalesced, and SMS is rate limited. */
    Cell_QueueFault(2);
    Cell_QueueFault(2);
    run(&m, 1000);
    assert(sms_commands == 1);
    run(&m, 61000);
    assert(sms_commands == 2);
    fail_publish = true;
    Cell_RequestTelemetry();
    run(&m, 1000);
    assert(!Cell_Diagnostics()->mqtt_connected && Cell_Diagnostics()->failures > 0);
    /* Nonzero URC after OK must not be counted as successful delivery. */
    assert(Cell_Diagnostics()->published == 1);
    fail_publish = false;
    run(&m, 31000);
    assert(Cell_Diagnostics()->mqtt_connected && Cell_Diagnostics()->published == 2);
    Cell_RequestTelemetry();
    run(&m, 1000);
    assert(Cell_Diagnostics()->published == 2); /* PB9 cannot bypass pacing. */
    run(&m, 5000);
    assert(Cell_Diagnostics()->mqtt_connected && Cell_Diagnostics()->published == 3);
    puts("PASS: modem AT state machine, SMS coalescing, MQTT prompts/URCs/failure/reconnect");
}
