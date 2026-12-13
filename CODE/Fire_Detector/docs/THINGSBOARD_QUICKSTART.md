# MQTT ThingsBoard — chạy thử đơn giản

Một ThingsBoard device tên `Fire_Gateway` đại diện tủ. Chưa cần node vẫn gửi được telemetry.

## 1. Chuẩn bị trên ThingsBoard

1. Mở ThingsBoard đang sử dụng và đăng nhập tài khoản tenant.
2. Vào **Entities -> Devices**, tạo một device tên `Fire_Gateway`, profile mặc định.
3. Mở device, lấy **Access Token** trong phần credentials / Copy Access Token.
4. Xác định **MQTT host và port** của instance, không lấy nguyên URL trang web.
   Xem phần **Check connectivity** của device nếu có. MQTT TCP thường dùng port 1883,
   khác port giao diện web và khác cổng MQTT TLS 8883.

Không có sẵn ThingsBoard server/tài khoản/token trong project này. Không tự mặc định một
broker công cộng hoặc chèn token giả. Nếu dùng ThingsBoard Cloud, dùng MQTT host được
chỉ ra cho đúng vùng/tài khoản. Nếu instance bắt buộc TLS, bản TCP hiện tại cần bổ sung
cấu hình TLS/chứng chỉ cho modem trước khi sử dụng.

## 2. Điền duy nhất file cấu hình

Copy `Core/Inc/thingsboard_local.h.example` thành `Core/Inc/thingsboard_local.h`,
rồi điền host và token trong file local (Git đã bỏ qua file này):

```c
#define APP_MQTT_HOST "mqtt-host-cua-ban"
#define APP_MQTT_TOKEN "access-token-cua-Fire_Gateway"
#define APP_MQTT_PORT 1883u
```

Host không chứa `http://`, `https://`, `tcp://` hoặc `/...`.
`APP_APN` để trống nếu modem đã có PDP profile đúng; điền APN của SIM khi cần.
Đây là cấu hình ứng dụng, không thay đổi `.ioc`.

Kết nối dùng access token làm username, password bỏ trống, client ID `fire-panel-01`.
QoS1, topic `v1/devices/me/telemetry`; tủ tự reconnect khi mất kết nối.

## 3. Thao tác trên gateway

1. Build và nạp **firmware mới**. Đảm bảo SIM hoạt động và anten modem được nối đúng.
2. Gateway tự thử AT, SIM, đăng ký LTE rồi kết nối MQTT. ZigBee chạy độc lập.
3. Màn chính hiện `MQTT OK PB9:Gui ngay` khi MQTT đã kết nối.
4. **Bấm PB9 tại màn chính** để yêu cầu gửi ngay, không phải đợi chu kỳ 10 phút.
   Ở trang menu, PB9 vẫn là Enter, không phải nút gửi MQTT.
5. Trên ThingsBoard, mở `Fire_Gateway -> Latest telemetry` để xem dữ liệu.
6. Khi chỉ test gateway: `device_count=0`, `online_count=0` là bình thường.

Tủ cũng gửi sau khi kết nối lần đầu, mỗi 10 phút, và khi trạng thái alarm/fault tổng thay đổi.
Yêu cầu gửi trong lúc mất mạng được gộp; sau reconnect gửi snapshot mới nhất.

## 4. Các key để dựng màn hình tối giản

| Key | Nghĩa |
|---|---|
| `device_count` | Số thiết bị đã đăng ký |
| `online_count` | Số thiết bị đã báo cáo từ lúc boot và chưa timeout |
| `system_alarm` | Có thiết bị báo cháy |
| `system_fault` | Có thiết bị lỗi/pin thấp/mất liên lạc |
| `d01_used` | Slot thiết bị 1 đã đăng ký hay chưa |
| `d01_kind` | 1=khói/nhiệt, 2=nút ấn, 3=chuông/đèn |
| `d01_status` | 0=OK, 1=pin thấp, 2=lỗi, 3=offline |
| `d01_alarm` | Thiết bị 1 đang báo cháy |
| `d01_temp` | Nhiệt độ thiết bị 1, độ C |

Các nhóm `d02_*` đến `d30_*` có cùng cấu trúc. Bắt đầu bằng Latest telemetry là đủ để
kiểm tra kết nối. Nếu tạo dashboard, dùng Fire_Gateway làm datasource, thêm hai card số
cho số thiết bị và hai indicator cho alarm/fault; chưa có dashboard tự tạo trên server.

## 5. Khi chưa kết nối được

- `MQTT CHUA CAU HINH`: host hoặc token còn trống khi build.
- `MQTT CHUA KET NOI`: xem `Cell_Diagnostics()` trong debugger: `registered`, `phase`,
  `failures`, `published`; xem `FdUart_Stats(FD_UART_MODEM)` cho lỗi UART.
- Phân biệt host MQTT và địa chỉ web; kiểm tra token, APN, gói data và cổng TCP từ mạng SIM.
  Modem dùng 4G không thể truy cập trực tiếp địa chỉ LAN của PC chỉ vì PC mở được trang web.
- Thành công chỉ được đếm khi modem trả `+CMQTTPUB: 0,0`, không chỉ chữ `OK`.
- Test host chỉ mô phỏng AT/URC; chưa xác nhận kết nối thật khi chưa có host/token.

Tài liệu giao thức:
[ThingsBoard MQTT API](https://thingsboard.io/docs/reference/mqtt-api/getting-connected/).

## Bản sửa E18 đi kèm

Sau reset và đặt lại cấu hình, E18 chưa có mạng phải nhận lệnh `00 02` để tạo mạng. Firmware
đã thêm bước này, chờ tối đa 15 giây cho mạng hình thành rồi xác minh status và đóng
permit-join. Tạo mạng không cần cấp nguồn node. Cũng xử lý trường hợp module thông báo
boot `80 00` mà không trả reset ACK. Khi ready, xóa mã E0 cũ.

Trang chẩn đoán có thêm `R:ttcc TX:cc S:n`: type/code khung nhận cuối, mã lệnh đã gửi
và bước cấu hình. Trong debugger, `ZB_Diagnostics()->last_frame` giữ khung nhận cuối.
