# Firmware tủ trung tâm báo cháy

Firmware cho STM32F103VET6, module ZigBee E18 và modem A7670C. Điểm vào ứng dụng là
`App_Init()` và `App_Task()` trong các vùng USER CODE của `main.c`. Không dùng RTOS,
không cấp phát heap; các tác vụ chạy hợp tác và trao đổi qua dữ liệu có chủ sở hữu rõ ràng.

**Trạng thái:** đã biên dịch/link ARM và chạy test trên máy; chưa nạp hay kiểm thử trên PCB.
File `.ioc`, các hàm `MX_*`, clock và cấu hình ngắt do CubeMX sinh được giữ nguyên.
Bản nguồn trước khi sửa nằm trong `tmp/pre_modular_firmware/`.

## Việc cần sửa trong CubeMX trước khi chạy mạch

PCB đã được người dùng xác nhận theo `Mach chinh (1).pdf`. Cấu hình hiện tại lệch sơ đồ:

| Tín hiệu | Cấu hình hiện tại | Cần cấu hình theo PCB | Mức lúc khởi tạo |
|---|---|---|---|
| RELAY1 | PB3 | **PB5, GPIO Output Push Pull** | LOW |
| RELAY2 | PB4 | PB4, giữ nguyên | LOW |
| OUT1 | PB5 | **PB7, GPIO Output Push Pull** | HIGH |
| OUT2 | PB6 | PB6, giữ nguyên | HIGH |
| A7670C_PWK | PA15, mặc định LOW | PA15, đặt initial level HIGH | HIGH |

PB3 không nối đầu ra trong sơ đồ này. Sau khi chuyển các nhãn, đặt PB3 về Analog hoặc
trạng thái không sử dụng trong CubeMX. Đừng nhầm **nhãn nút PB5** (PC3) với **chân MCU PB5**.

Ứng dụng có kiểm tra mapping `RELAY1/RELAY2/OUT1/OUT2` và không điều khiển relay khi mapping
sai. Đây chỉ là kiểm tra nhãn/pin, không xác minh được dây nối hoặc lỗi phần cứng.

Các cấu hình đang đủ, cần giữ khi generate:

- USART3: PB10 TX/PB11 RX, 115200, 8N1, bật USART3 global interrupt.
- UART4: PC10 TX/PC11 RX, 115200, 8N1, bật UART4 global interrupt.
- SYS Debug = Serial Wire, giải phóng các chân JTAG đang dùng cho GPIO.
- Reset E18: PB15 output HIGH; NWK_KEY: PB12 output HIGH.
- PB2=PA11; PB3..PB9=PC1..PC7, input active LOW. Sơ đồ có điện trở kéo lên ngoài.
- LCD 8 bit PE0..PE7, RS=PE8, RW=PE9, E=PE10, backlight=PE11; buzzer PE12.
- 74HC595: DATA=PA7, SCK=PA5, LATCH=PA4, CLEAR=PD14.
- AC_DETECT PA12 active LOW. HSE 8 MHz như cấu hình hiện tại.

**Chỉ người dùng sửa `.ioc` và generate.** Sau đó refresh project trong CubeIDE, kiểm tra
còn `App_Init()`/`App_Task()` trong USER CODE, clean/rebuild để IDE nhận tất cả file `fd_*.c`.
Linker phải giữ **FLASH LENGTH = 508K**: 4 KB cuối được dành cho lưu đăng ký và nhật ký.
Script build độc lập từ chối build nếu phần dành riêng này bị mất sau generate.
Không cần thêm timer/DMA/RTC để compile bản này.

## Cấu trúc và hợp đồng các module

| Module | Đầu vào | Đầu ra/trách nhiệm |
|---|---|---|
| `fd_app` | Tick, bản tin, phím | Điều phối các module, quy trình đăng ký một node |
| `fd_model` | MAC/short/ID/kiểu, báo cáo 4 byte | Bảng 30 thiết bị, kiểm tra nguồn, tổng hợp cháy/lỗi, timeout, JSON |
| `fd_protocol` | Byte UART | Khung E18 đủ chiều dài và XOR8 hợp lệ; không phụ thuộc HAL |
| `fd_uart` | HAL UART RX/TX/error callbacks | Ring buffer RX/TX, phục hồi RX lỗi, bộ đếm overflow |
| `fd_zigbee` | Khung E18 và yêu cầu gửi | State machine khởi tạo, mở/đóng mạng, unicast, tra địa chỉ |
| `fd_cellular` | Model và yêu cầu SMS/telemetry | State machine AT, đăng ký LTE, SMS, MQTT, backoff/reconnect |
| `fd_storage` | Snapshot đăng ký + log | Hai trang Flash luân phiên, generation, CRC32, commit marker |
| `fd_board` | Model, trạng thái hệ thống, phím GPIO | Relay/còi/LED, debounce, LCD cập nhật từng ký tự |
| `fd_ui` | Phím đã debounce và model | Màn bình thường, cảnh báo, danh sách, log, đăng ký, chẩn đoán |
| `fd_clock` | Uptime + `AT+CCLK?` | UTC phần mềm, hiển thị GMT+7 hoặc nhãn uptime khi chưa đồng bộ |

Header có chú thích `[in]`, `[out]`, điều kiện gọi và giá trị trả về. ISR chỉ chuyển byte
và cập nhật chỉ số; không xử lý nghiệp vụ, không ghi Flash, không vẽ LCD trong ISR.
Chỉ `fd_uart.c` sở hữu các HAL UART callbacks. Các file test cũ `A7670.c`,
`zigbee_e18.c`, `bell_and_output.c` được thay bằng ghi chú chuyển module để tránh còn hai
implementation cạnh tranh; bản cũ có trong backup.

## Cấu hình ZigBee và giao thức

Trong `Core/Inc/app_config.h`:

- Theo xác nhận của người dùng: **PANID `0x2026`, kênh 19 decimal**.
- UART little endian: PANID truyền `26 20`; channel truyền `13` HEX.
- Màn chẩn đoán hiển thị kênh decimal và PANID HEX: `CH:19 PAN:2026 T:0`.
- Reset trước, chờ boot rồi mới đặt type/PAN/channel/power và tạo mạng. Không reset lại
  ngay sau các lệnh đặt cấu hình. Bản cũ đã diễn giải nhầm byte ghi tay; không dùng
  `0x2620` hoặc channel `0x19` cho yêu cầu hiện tại.
- Payload node -> tủ: `[ID, status, alarm, temperature]`, đúng **4 byte**.
- `status`: 0=OK, 1=Low Bat, 2=Error; `alarm`: 00/FF; nhiệt độ 0..75.
- Kiểu 1: khói/nhiệt; kiểu 2: nút ấn (temperature=0); kiểu 3: chuông/đèn
  (temperature=0 và alarm=0).
- Payload tủ -> node: `[ID, system_alarm, 0, 0]`.
- Ebyte cluster `0xFC08`, manufacturer `0x2000`, control command **0x00 UartSend/DataNotify**.
  Byte command direction là C2S/S2C, không phải mã UartSend/SetDstAddr/SetBaud.
  Các giá trị này theo datasheet, sửa lỗi khung test cũ dùng manufacturer=0 và command=1.
- Khung data RX kiểm tra source short, endpoint, cluster, manufacturer, direction, command,
  chiều dài và checksum trước khi dùng. Node tự khai ID của node khác sẽ bị loại.

Nếu E18 đã ở mạng đúng cấu hình, giữ mạng đó và đóng permit-join lúc boot.
Nếu chưa có mạng, cấu hình coordinator/PAN/channel/power rồi khởi động lại và xác minh.
Nếu đang có mạng khác cấu hình, hiển thị lỗi; không tự hủy mạng. Để chuyển cấu hình:
PB2 qua trang chẩn đoán -> PB9 -> xem cảnh báo -> PB9 xác nhận, hoặc PB5 hủy.
Thao tác này rời mạng cũ và áp dụng cấu hình mới; các node cần join lại.

## Đăng ký và nhận lại thiết bị

1. Bấm PB8. Tủ yêu cầu mở mạng 180 giây, D48 nháy 1 Hz trong thời gian chờ.
2. Bật/join **một** thiết bị. Thông báo `80 04` chứa MAC 8 byte + short 2 byte + loại node ZigBee.
3. Tủ giữ candidate, yêu cầu đóng mạng, D48 sáng; UP/DOWN chọn ID 1..30, PB9 xác nhận.
4. UP/DOWN chọn kiểu 1..3, PB9 xác nhận và lưu Flash. PB5 hủy.
5. Nếu hai MAC mới xuất hiện trong cùng phiên, báo ambiguous, yêu cầu làm lại.
6. Giới hạn 180 giây chỉ áp dụng lúc chờ node join. Khi đã nhận node và đang nhập số/loại,
   thông tin được giữ cho đến PB9 lưu hoặc PB5 hủy, không bị xóa khi cửa sổ radio hết hạn.

Bảng lưu: **MAC + Short Address + ID + kiểu ứng dụng**. Loại node ZigBee trong `80 04`
không phải kiểu khói/nút/chuông; kiểu ứng dụng do người dùng chọn.
Không tự ghi đè ID hoặc gán cùng MAC cho hai ID. Không tự xóa đăng ký khi node rời mạng.
Một MAC đã đăng ký báo short mới sẽ cập nhật bảng nhưng giữ ID/kiểu.

Sau reboot, short lưu Flash chưa được tin dùng ngay. Tủ tra lại short theo MAC bằng ZDO
`01/00`, nhận `81/00`, hoặc chờ thông báo `80/04`, rồi mới chấp nhận báo cáo.
Tra từng node chưa xác minh, tối đa một lần gửi mỗi 5 giây để hạn chế lưu lượng.

**Firmware node không nằm trong project này.** Node phải gửi đúng ID đã đăng ký và định dạng
trên. Bản tin 4 byte trong yêu cầu chưa có lệnh cấp ID, nên tủ không tự lập trình ID cho node.
Permit-join và bảng đăng ký ứng dụng không phải cơ chế whitelist/xác thực MAC ở tầng radio.

## Cháy, lỗi, đầu ra và giao diện

- Tổng hợp OR cảnh báo của tất cả thiết bị. Node bình thường không được tắt cảnh báo node khác.
- Relay1 và buzzer bật khi có cháy. PB6 tắt đầu ra; D43 và trạng thái alarm vẫn còn.
- Relay2 bật khi có lỗi thiết bị/pin thấp/mất liên lạc. PB7 tắt đầu ra lỗi; D42 vẫn báo lỗi.
- Một node khác phát sinh cháy/lỗi mới sẽ bật lại đầu ra tương ứng sau khi đã mute.
- Node đang cháy rồi mất liên lạc vẫn giữ báo cháy, đồng thời báo lỗi liên lạc.
- Timeout: kiểu 1/2 **15 phút**; kiểu 3 **40 phút**. Sau boot có khoảng chờ tương ứng.
- Khi nhận báo cáo hợp lệ, xếp phản hồi unicast; khi alarm toàn hệ thống thay đổi, xếp gửi
  tới các node; khi đang alarm, lặp một lượt mỗi **30 giây**. Giãn gửi ít nhất 50 ms.
- Node ngủ có thể không nhận được lượt gửi; khi thức và báo cáo sẽ được trả lời lại.
- D7..D36 ứng với ID1..30: ON=cháy, flash=lỗi, OFF=bình thường/chưa dùng. Cháy ưu tiên hơn lỗi.
- D41 báo lỗi hệ thống (mapping/NVM/ZigBee/modem); D44 chớp khi nhận khung ZigBee hợp lệ;
  D46/D47 phản ánh đầu ra cháy/lỗi; D49 phản ánh AC_DETECT. D39/D40/D45 chưa có chức năng
  được định nghĩa nên giữ tắt.
- PB2 chuyển các trang: bình thường -> danh sách node -> nhật ký -> chẩn đoán -> bình thường.
  PB3/PB4 cuộn; PB5 thoát/hủy; PB9 xác nhận. Cháy mới đưa về màn cảnh báo.
- Hai đầu ra solid state giữ tắt (HIGH), không dùng theo yêu cầu.

## ThingsBoard MQTT và SMS

Số nhận SMS lỗi: **0913366024**. Không còn lệnh SMS test chạy tự động lúc boot.
Mỗi thiết bị phát sinh lỗi được xếp gửi; lặp cùng thiết bị đang chờ được gộp, giãn tối thiểu
60 giây giữa các SMS; tối đa 3 lần thử mỗi thông báo. Có bộ đếm gửi thành công/thất bại.

Hướng dẫn ngắn: [THINGSBOARD_QUICKSTART](docs/THINGSBOARD_QUICKSTART.md).
Broker/token đang để trống vì chưa có server. Khi có ThingsBoard, mở
`Core/Inc/thingsboard_local.h.example`, copy thành `thingsboard_local.h` và điền
thông tin riêng vào file local (được Git bỏ qua):

```c
#define APP_MQTT_HOST "your-thingsboard-host"
#define APP_MQTT_TOKEN "device-access-token"
#define APP_MQTT_PORT 1883u
#define APP_APN ""  /* APN cua SIM neu nha mang yeu cau */
```

Access token là MQTT username, password bỏ trống; publish QoS1 vào
`v1/devices/me/telemetry`. Bản này dùng MQTT TCP; chưa cấu hình chứng chỉ/TLS.
Mô hình ThingsBoard hiện tại là **một device đại diện tủ**, có các key cho 30 node;
không tự tạo 30 ThingsBoard device/gateway entity và chưa có dashboard/server trong repo.
Xem [ThingsBoard MQTT API](https://thingsboard.io/docs/edge/reference/apis-and-sdks/mqtt-api/).

Ví dụ key: `system_alarm`, `system_fault`, `d01_used`, `d01_kind`, `d01_status`,
`d01_alarm`, `d01_temp`, ... đến `d30_*`. Status bổ sung 3=offline.
Gửi mỗi 10 phút và khi alarm/fault tổng thay đổi; PB9 ở màn chính yêu cầu gửi ngay. Sau lỗi publish, reconnect và thử lại
snapshot mới nhất; chưa có hàng đợi telemetry lịch sử khi mất mạng.

AT không chặn luồng ZigBee trong lúc chờ mạng/SMS/MQTT. Phải nhận kết quả URC thành công
`+CMQTTPUB: 0,0` mới tính publish thành công, không chỉ dựa vào chữ `OK`.
Modem không kết nối hoặc chưa có MQTT không làm dừng xử lý báo cháy tại tủ.

## Lưu trữ, thời gian và debug

Hai trang 2KB tại `0x0807F000` và `0x0807F800` lưu snapshot có version/generation/CRC32.
Ghi sang trang còn lại, commit cuối; bản cũ giữ nguyên cho đến khi bản mới hoàn tất.
Đăng ký được xác nhận sau khi commit thành công. Các thay đổi khác được gộp và lưu tối đa
mỗi 10 giây khi TX đang rỗi; nhật ký vòng giữ 64 sự kiện gần nhất. Dữ liệu mới trong cửa sổ
chưa commit có thể mất nếu cắt nguồn. Flash có giới hạn tuổi thọ; không ghi mỗi heartbeat.
Mass erase khi nạp firmware sẽ xóa cả đăng ký/log.

Thời gian lấy qua `AT+CCLK?`, kiểm tra lịch/timezone rồi hiển thị GMT+7. Chưa dùng RTC pin
backup vì `.ioc` chưa bật RTC. Khi chưa đồng bộ, màn hình/log ghi `UP ...s` thay vì giả ngày
giờ đúng. Nếu cần lịch liên tục khi mất nguồn/mất sóng, bước tiếp theo là người dùng bật
LSE/RTC trong CubeMX và tích hợp RTC; phần đó chưa được triển khai trong bản này.

Biến để watch/debug: `model`, `candidate`, `diag` trong từng module; hoặc gọi
`App_Model()`, `ZB_Diagnostics()`, `Cell_Diagnostics()`, `FdUart_Stats()`.
Có đếm checksum/length/timeout, báo cáo bị loại, UART overflow/error, thất bại gửi ZB,
SMS/MQTT. Mã ZB E0=timeout, E1=thiếu status, E2=sai cấu hình mạng, E3=thiếu phản hồi.

LCD cập nhật mỗi lần tối đa một ký tự hoặc một lệnh cursor; driver cũ vẫn delay khoảng
2 ms/lệnh. Ngoại lệ đồng bộ còn lại là init LCD và ghi/xóa Flash. Xóa Flash nội trên F1
có thể làm CPU/ISR bị chờ, mất byte UART; cần thử burst thực tế. Nếu yêu cầu không mất byte
ngay cả lúc ghi NVM, cần đưa trình ghi/ISR vào RAM hoặc dùng NVM ngoài và đánh giá lại timing.
Chưa bật watchdog vì đây là cấu hình CubeMX do người dùng quản lý.

## Build và kiểm tra

```powershell
./tools/test_core.ps1
./tools/build_firmware.ps1
```

Test host cần GCC native (máy này có MSYS2 GCC). Build target tự tìm ARM GCC 13.3 của
STM32CubeIDE, hoặc truyền `-Gcc <duong-dan-arm-none-eabi-gcc.exe>`.
Kết quả trong `build/firmware/Fire_Detector.elf` và `.hex`; script không nạp thiết bị.
Trong CubeIDE: refresh rồi clean/build để sinh lại makefile cho các source mới.
Các object/ELF cũ trong `Debug/` chưa phải bản firmware mới do script này tạo.

Các test hiện có:

- Domain: chống trùng ID/MAC/short, remap, báo cáo sai nguồn, hai node alarm, mute/rearm,
  timeout qua tick rollover, log vòng, kích thước JSON.
- Parser: max frame 257 byte, XOR sai, chiều dài sai, frame dở, timeout và 100.000 byte noise.
- Storage: ngắt ở **từng** halfword lúc ghi, giữ snapshot trước, CRC hỏng quay lại bản cũ.
- Cellular: prompt `>`, URC trước/sau OK, SMS gộp/rate limit, publish lỗi và reconnect/retry.
- App/UI: mở/đóng mạng, phím đăng ký, hai candidate gây mơ hồ, lưu lỗi hoàn tác, MAC đổi short,
  phản hồi unicast, tổng hợp đầu ra và lỗi mất liên lạc.

Sau khi sửa `.ioc`, cần kiểm chứng trên mạch: đúng relay/OUT polarity và LED order; UART
E18 thực tế đúng manufacturer/command/endpoint; cold boot có mạng cũ; ngủ/thức; nhiều node
alarm/mute/rejoin; cắt nguồn lúc lưu; SIM/SMS; MQTT với broker/token thật. Chưa có bằng chứng
hardware cho các đường này nên không coi test host là kết quả nghiệm thu hệ báo cháy.
