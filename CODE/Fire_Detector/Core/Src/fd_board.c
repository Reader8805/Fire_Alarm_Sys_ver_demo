#include "fd_board.h"
#include "LCD.h"
#include "LED.h"
#include <string.h>
typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;
    FdKey key;
} KeyPin;
static const KeyPin keys[] = {
    {PB2_GPIO_Port, PB2_Pin, KEY_MENU},      {PB3_GPIO_Port, PB3_Pin, KEY_DOWN},
    {PB4_GPIO_Port, PB4_Pin, KEY_UP},        {PB5_GPIO_Port, PB5_Pin, KEY_CANCEL},
    {PB6_GPIO_Port, PB6_Pin, KEY_FIRE_MUTE}, {PB7_GPIO_Port, PB7_Pin, KEY_FAULT_MUTE},
    {PB8_GPIO_Port, PB8_Pin, KEY_JOIN},      {PB9_GPIO_Port, PB9_Pin, KEY_ENTER}};
static bool mapping_ok;
static char desired[4][20], shown[4][20];
static unsigned display_pos;
static bool cursor_set;
bool Board_MappingOK(void) {
    return mapping_ok;
}
bool Board_ACPresent(void) {
    return HAL_GPIO_ReadPin(AC_DETECT_GPIO_Port, AC_DETECT_Pin) == GPIO_PIN_RESET;
}
bool Board_Init(void) {
    /* Schematic: PB3 is unused; REL1 PB5, REL2 PB4, OUT1 PB7, OUT2 PB6. */
    mapping_ok = RELAY2_GPIO_Port == GPIOB && RELAY2_Pin == GPIO_PIN_4 && OUT2_GPIO_Port == GPIOB &&
                 OUT2_Pin == GPIO_PIN_6;
#if APP_BOARD_USES_IOC_MAPPING
    mapping_ok = mapping_ok && RELAY1_Pin == GPIO_PIN_3 && OUT1_Pin == GPIO_PIN_5;
#else
    mapping_ok = mapping_ok && RELAY1_Pin == GPIO_PIN_5 && OUT1_Pin == GPIO_PIN_7;
#endif
    mapping_ok = mapping_ok && RELAY1_GPIO_Port == GPIOB && OUT1_GPIO_Port == GPIOB;
    if (mapping_ok) {
        HAL_GPIO_WritePin(RELAY1_GPIO_Port, RELAY1_Pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(RELAY2_GPIO_Port, RELAY2_Pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(OUT1_GPIO_Port, OUT1_Pin, GPIO_PIN_SET);
        HAL_GPIO_WritePin(OUT2_GPIO_Port, OUT2_Pin, GPIO_PIN_SET);
    } else {
        /* Do not drive mislabelled OUT1 high: on PDF PCB it is REL1! */
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_SET);
    }
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(IC_74HC595_CLEAR_GPIO_Port, IC_74HC595_CLEAR_Pin, GPIO_PIN_SET);
    HC595_ShiftOut(UINT32_MAX);
    HAL_GPIO_WritePin(GPIOD,
                      GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_7 | GPIO_PIN_8 |
                          GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13,
                      GPIO_PIN_SET);
    LCD_Init();
    memset(desired, ' ', sizeof(desired));
    memset(shown, 0, sizeof(shown));
    return mapping_ok;
}
FdKey Board_Key(uint32_t now) {
    static uint8_t raw[8], stable[8];
    static uint32_t changed[8];
    FdKey result = KEY_NONE;
    for (unsigned i = 0; i < 8; ++i) {
        uint8_t pressed = HAL_GPIO_ReadPin(keys[i].port, keys[i].pin) == GPIO_PIN_RESET;
        if (raw[i] != pressed) {
            raw[i] = pressed;
            changed[i] = now;
        }
        if (raw[i] != stable[i] && (uint32_t)(now - changed[i]) >= 35) {
            stable[i] = raw[i];
            if (stable[i] && result == KEY_NONE)
                result = keys[i].key;
        }
    }
    return result;
}
static void led(uint16_t pin, bool on) {
    HAL_GPIO_WritePin(GPIOD, pin, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}
void Board_Outputs(const FdModel *m, bool sys, uint8_t join, uint32_t rx, uint32_t now) {
    bool fire = m->fire && !m->fire_muted, fault = m->fault && !m->fault_muted;
    if (mapping_ok) {
        HAL_GPIO_WritePin(RELAY1_GPIO_Port, RELAY1_Pin, fire ? GPIO_PIN_SET : GPIO_PIN_RESET);
        HAL_GPIO_WritePin(RELAY2_GPIO_Port, RELAY2_Pin, fault ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, fire ? GPIO_PIN_SET : GPIO_PIN_RESET);
    led(GPIO_PIN_2, sys);
    led(GPIO_PIN_3, m->fault);
    led(GPIO_PIN_7, m->fire);
    led(GPIO_PIN_8, (uint32_t)(now - rx) < 100u);
    led(GPIO_PIN_10, fire);
    led(GPIO_PIN_11, fault);
    led(GPIO_PIN_12, join == 2 || (join == 1 && ((now / 500u) & 1u)));
    led(GPIO_PIN_13, Board_ACPresent());
    uint32_t bits = UINT32_MAX;
    for (unsigned i = 0; i < APP_NODE_COUNT; ++i) {
        const FdNode *n = &m->nodes[i];
        bool on =
            n->reg.id && (n->fire || ((n->offline || n->status != FD_OK) && ((now / 500u) & 1u)));
        if (on)
            bits &= ~(1u << i);
    }
    static uint32_t last = 0;
    if (last != bits) {
        HC595_ShiftOut(bits);
        last = bits;
    }
}
void Board_Line(unsigned row, const char *text) {
    if (row >= 4 || !text)
        return;
    size_t n = strlen(text);
    if (n > 20)
        n = 20;
    memset(desired[row], ' ', 20);
    memcpy(desired[row], text, n);
}
void Board_DisplayTask(uint32_t now) {
    static uint32_t last;
    if ((uint32_t)(now - last) < 3u)
        return;
    last = now;
    unsigned row = display_pos / 20u, col = display_pos % 20u;
    if (desired[row][col] != shown[row][col]) {
        if (!cursor_set) {
            LCD_SetCursor(row, col);
            cursor_set = true;
            return;
        }
        LCD_SendData((uint8_t)desired[row][col]);
        shown[row][col] = desired[row][col];
    }
    cursor_set = false;
    display_pos = (display_pos + 1u) % 80u;
}
