# Kết quả kiểm tra — 07/11/2026

Đã thực hiện trên máy phát triển, không kết nối/nạp MCU và không gửi SMS thật.

| Kiểm tra | Kết quả |
|---|---|
| GCC native: domain, parser, clock, telemetry | PASS |
| Mô phỏng Flash: ngắt từng halfword + CRC fallback | PASS |
| Modem giả lập: SMS, MQTT prompt/URC, lỗi, reconnect/retry | PASS |
| Tích hợp app/UI với transport và phần cứng giả lập | PASS |
| ZigBee giả lập: mạng sai cấu hình, xác nhận tạo lại mạng, health probe | PASS |
| ARM GCC 13.3: toàn bộ source target, startup, linker | PASS |
| `-Wall -Wextra -Werror`, `-Og`, Cortex-M3 | Không warning/error |
| RAM tĩnh + vùng heap/stack theo linker | 23.624 byte / 65.536 byte |
| Flash chương trình | 28.948 byte / 520.192 byte |
| Flash riêng cho snapshot | 4.096 byte cuối, hai trang 2KB |
| SHA256 `.ioc` so với backup trước sửa | Giống nhau; agent không sửa `.ioc` |

Lệnh lặp lại:

```powershell
./tools/test_core.ps1
./tools/build_firmware.ps1
```

Compiler ARM: STM32CubeIDE GNU Tools for STM32 13.3.rel1.
Các file ELF/HEX mới nằm trong `build/firmware/`, không phải thư mục `Debug/` cũ.

Kết quả này xác nhận code compile/link và các hành vi mô phỏng đã liệt kê, không xác nhận
UART/RF/modem/relay thực tế. `.ioc` hiện vẫn có mapping đầu ra cũ; phải sửa theo README và
generate/rebuild trước khi dùng firmware trên PCB. MQTT chưa có broker/token để thử thật.
Các thao tác ngủ/thức node, xóa Flash khi UART đang nhận, nguồn khởi động và thời gian mất
mạng cần đo trên mạch. Chưa có RTC backup, watchdog, TLS hoặc lưu telemetry offline.
