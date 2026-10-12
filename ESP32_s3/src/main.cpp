#include <Arduino.h>

#define ZB_RX 16 // Nối với TX của E18
#define ZB_TX 17 // Nối với RX của E18

#define SEND_INTERVAL 10000 // 10 giây gửi 1 lần

uint32_t last_send_time = 0;
uint8_t device_id = 0x05; 

void wakeUpE18(void);
void E18_Node_Init(void);
void Node_Process_Task(void);
uint8_t E18_ExecCmd(uint8_t type, uint8_t code, uint8_t *data, uint8_t data_len, uint32_t timeout);

void setup() {
    Serial.begin(115200);
    delay(2000); 
    
    Serial.println("\n======================================");
    Serial.println("--- SLEEPING NODE ESP32-S3 (AUTO) ---");
    Serial.println("======================================");

    Serial1.begin(115200, SERIAL_8N1, ZB_RX, ZB_TX); 

    // Tự động quét trạng thái, thoát mạng, cấu hình
    E18_Node_Init(); 
    
    last_send_time = millis() - SEND_INTERVAL; 
}

void loop() {
    Node_Process_Task();
}

/* ==============================================================
 * HÀM ĐÁNH THỨC MODULE E18 TỪ CHẾ ĐỘ NGỦ
 * ============================================================== */
void wakeUpE18(void) {
    // 6 byte 0xFF để đánh thức E18
    uint8_t wake_bytes[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    Serial1.write(wake_bytes, 6);
    delay(50); 
    while(Serial1.available()) Serial1.read(); 
}

/* ==============================================================
 * HÀM AUTO-CHECK & CẤU HÌNH NODE
 * ============================================================== */
void E18_Node_Init(void) {
    wakeUpE18();
    Serial.println("[INIT] Dang quet trang thai E18...");
    uint8_t cmd_status[] = {0x55, 0x03, 0x00, 0x00, 0x00};
    Serial1.write(cmd_status, sizeof(cmd_status));
    
    uint32_t start_t = millis();
    uint8_t dev_type = 0xFF;
    uint8_t net_status = 0xFF;
    uint16_t current_panid = 0xFFFF;
    uint8_t current_channel = 0x00;
    bool got_status = false;

    while (millis() - start_t < 1500) {
        if (Serial1.available() >= 5) {
            uint8_t buf[64];
            int len = 0;
            while(Serial1.available() && len < 64) {
                buf[len++] = Serial1.read();
                delay(2);
            }
            
            if(buf[0] == 0x55 && buf[2] == 0x00 && buf[3] == 0x00) {
                net_status = buf[4];
                dev_type = buf[5];
                if (net_status == 0x00 && len >= 0x11) {
                    current_channel = buf[14];
                    current_panid = buf[15] | (buf[16] << 8); 
                }
                got_status = true;
                break;
            }
        }
    }

    if (got_status) {
        Serial.printf("[INIT] Net Status: %02X | DevType: %02X | PANID: %04X\n", net_status, dev_type, current_panid);
        
        // LUÔN LUÔN ÉP THOÁT MẠNG ĐỂ JOIN TỪ ĐẦU
        if (net_status == 0x00 || net_status == 0x02) {
            Serial.println("[INIT] => Thuc hien THOAT MANG...");
            uint8_t payload_leave[] = {0x01, (uint8_t)(current_panid & 0xFF), (uint8_t)(current_panid >> 8), current_channel};
            E18_ExecCmd(0x00, 0x04, payload_leave, 4, 1000);
            delay(1000);
        }

        Serial.println("[INIT] Ghi cau hinh: Mode Sleeping Node (0x03)...");
        uint8_t p_type[] = {0x03}; 
        E18_ExecCmd(0x00, 0x05, p_type, 1, 500);

        Serial.println("[INIT] Ghi cau hinh: PANID 0x2026...");
        uint8_t p_panid[] = {0x26, 0x20}; 
        E18_ExecCmd(0x00, 0x08, p_panid, 2, 500);

        Serial.println("[INIT] Dang Reboot E18...");
        uint8_t p_reset[] = {0x00, 0xFF, 0xFF, 0x00};
        E18_ExecCmd(0x00, 0x04, p_reset, 4, 1000);
        delay(3000); 
        while(Serial1.available()) Serial1.read();

        Serial.println("[INIT] Phat lenh Join mang...");
        wakeUpE18();
        E18_ExecCmd(0x00, 0x02, NULL, 0, 1000);
        delay(1000);

        Serial.println("[INIT] => SETUP HOAN TAT! San sang truyen du lieu.");

    } else {
        Serial.println("[ERROR] Khong the giao tiep voi module E18!");
    }
}

/* ==============================================================
 * HÀM XỬ LÝ GỬI VÀ NHẬN
 * ============================================================== */
void Node_Process_Task(void) {
    if (millis() - last_send_time >= SEND_INTERVAL) {
        last_send_time = millis();

        uint8_t current_status = 0x00; 
        uint8_t simulated_temp = random(30, 60); 
        uint8_t alarm_state = (simulated_temp > 50) ? 0xFF : 0x00; 

        Serial.printf("\n[AUTO] Gui Data -> GW | ID:%02X, Status:%02X, Alarm:%02X, Temp:%dC\n", 
                      device_id, current_status, alarm_state, simulated_temp);
        
        wakeUpE18();

        uint8_t frame[64];
        frame[0] = 0x55; 
        frame[1] = 0x13; 
        frame[2] = 0x02; // ZCL_SEND
        frame[3] = 0x0F; // ZCL_CMD
        
        frame[4] = 0x00; 
        frame[5] = 0x00; // Target Addr (0x0000 = Gateway)
        frame[6] = 0x00; 
        frame[7] = 0x01; // Target Port
        frame[8] = 0x00; // SeqNum 
        frame[9] = 0x00; // Direction
        frame[10] = 0x08; 
        frame[11] = 0xFC; 
        frame[12] = 0x00; // ManuCode L (ĐÚNG CHUẨN)
        frame[13] = 0x00; // ManuCode H
        frame[14] = 0x00; 
        frame[15] = 0x01; // CmdID = 0x01 (ĐÚNG CHUẨN)

        frame[16] = device_id;
        frame[17] = current_status;
        frame[18] = alarm_state;
        frame[19] = simulated_temp;

        uint8_t cs = 0;
        for (int i = 2; i <= 19; i++) cs ^= frame[i];
        frame[20] = cs;

        Serial1.write(frame, 21);

        Serial.print("TX Raw: ");
        for (int i = 0; i <= 20; i++) Serial.printf("%02X ", frame[i]);
        Serial.println();
    }

    if (Serial1.available()) {
        Serial.print("RX: ");
        while (Serial1.available()) {
            uint8_t b = Serial1.read();
            Serial.printf("%02X ", b);
            delay(1); 
        }
        Serial.println();
    }
}

uint8_t E18_ExecCmd(uint8_t type, uint8_t code, uint8_t *data, uint8_t data_len, uint32_t timeout) {
    wakeUpE18();
    uint8_t frame[64];
    uint8_t len = 3 + data_len;

    frame[0] = 0x55; frame[1] = len; frame[2] = type; frame[3] = code;
    uint8_t cs = type ^ code;
    for (int i = 0; i < data_len; i++) {
        frame[4 + i] = data[i];
        cs ^= data[i];
    }
    frame[4 + data_len] = cs;

    Serial1.write(frame, 5 + data_len);

    uint32_t start_t = millis();
    while (millis() - start_t < timeout) {
        if (Serial1.available() >= 5) {
            delay(10);
            while(Serial1.available()) Serial1.read();
            return 0x00; 
        }
    }
    return 0xFF;
}