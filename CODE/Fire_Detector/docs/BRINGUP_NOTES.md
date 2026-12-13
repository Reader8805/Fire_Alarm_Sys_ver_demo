# Bản vá bring-up 07/11/2026

## E2 khi chỉ bật gateway

E2 được đặt khi phản hồi status báo module có mạng nhưng một trong ba giá trị không khớp:
type=00 (coordinator), channel=13 HEX (19 decimal), PANID=2026 (byte trên dây 26 20).
Đây là giá trị người dùng đã xác nhận; bản trước đã hiểu nhầm cách ghi HEX.
Firmware chỉ đọc kiểm tra lúc boot/health probe; mạng sai không tự bị hủy hay cấu hình lại.

Trang chẩn đoán mới hiện dòng `CH:xx PAN:xxxx T:x`. Ghi lại dòng này khi E2, trước khi
bấm xác nhận tạo mạng. Đây là giá trị E18 thực sự trả về, không phải cấu hình mong muốn.
Nếu gateway đã cấu hình mà lại E2, cần đối chiếu các giá trị này và khung status trong
`ZB_Diagnostics()->last_frame` để xác định sai kênh, PAN hay loại thiết bị. Chưa xác nhận
nguyên nhân trên hardware; không dùng thao tác tạo lại mạng lặp đi lặp lại để che lỗi.

## ThingsBoard thông báo vượt giới hạn transport

Bản trước tạo 154 key-value ngay cả khi chưa đăng ký node (4 trường tổng + 30*5 trường).
Đây là một nguồn có thể chạm giới hạn data points theo giây của tài khoản; ảnh thông báo
không đủ để xác nhận chính xác limit/plan nào bị chạm.

Bản mới:

- Chỉ gửi các node đã đăng ký. Không node: chỉ có 4 trường tổng.
- Chia thành tối đa 6 gói, mỗi gói tối đa 5 node + 4 trường tổng (29 key-value).
- Khoảng cách tối thiểu 5 giây giữa hai gói, kể cả yêu cầu PB9 liên tiếp.
- Bỏ các trang không có node; giữ chu kỳ định kỳ 10 phút và gửi khi alarm/fault thay đổi.
- PB9 khi đang gửi một lượt chỉ xếp yêu cầu mới; không tạo burst vượt khoảng giãn.

Sau nạp firmware, nếu tenant còn bị giới hạn theo phút/giờ, cần chờ cửa sổ giới hạn hồi
phục và xem API Usage/notification details trong ThingsBoard. Không có thời gian chờ cố
định áp dụng cho mọi limit. Không gửi liên tục lệnh test từ PC trong lúc chẩn đoán.

Giới hạn tham khảo:
[ThingsBoard Cloud subscription rate limits](https://thingsboard.io/docs/paas/reference/subscriptions/).

Lưu ý key của slot chưa sử dụng sẽ không xuất hiện trong Latest telemetry. Nếu dữ liệu
cũ từng được lưu trên server, việc bỏ gửi một key không tự xóa dữ liệu lịch sử đó.

## Sửa thứ tự reset/cấu hình

Theo phản hồi thực tế, E18 trả CH=0B, PAN=D86C, T=0. Điều này chứng minh mạng không
khớp, chưa đủ để khẳng định duy nhất cơ chế làm mất cấu hình. Bản mới chuyển reset
lên trước type/PAN/channel/power, truyền PAN/channel đích trong lệnh reset theo khung
khởi động trong ghi chú người dùng, rồi tạo mạng và đọc xác minh lại. Test giả lập kiểm
tra byte UART, thứ tự 4 lệnh đặt sau reset và boot lại không cấu hình lại mạng đúng.
Cần nạp và xác minh trên E18 thật; không coi test giả lập là bằng chứng đã hết E2.

## Xác nhận PB9 và định dạng LCD

Nút xác nhận nay xếp yêu cầu đọc status mới, thay vì chỉ chấp nhận khi cờ mismatch và
trạng thái FAULT cùng đúng ngay tại thời điểm bấm. Status mới quyết định giữ mạng đúng,
rời mạng sai, hoặc tạo mạng khi chưa có mạng. Có màn `DANG CAU HINH ZIGBEE` và
`LOI CAU HINH ZIGBEE` riêng; không dùng lỗi ID/MAC cho hành động tạo mạng nữa.
Test bao gồm xác nhận lúc BOOT, xác nhận mạng đã đúng mà không cấu hình lại, và hai lần
ENTER đi từ chẩn đoán -> xác nhận -> tiến trình trong UI thật.

LCD hiện kênh theo decimal, PANID theo HEX: mục tiêu là `CH:19 PAN:2026 T:0`.
Trên UART vẫn là channel `13` HEX và PAN bytes `26 20`; không có thay đổi giá trị RF
trong việc đổi cách hiển thị LCD này.

## Phản hồi thực tế: ERR FF, R:0004 TX:04 S:1

Đây là E18 trả status FF (operation invalid) cho CFG_RESET 00/04 ở bước reset.
Bản trước đã điền PAN/kênh đích vào lệnh reset. Bản hiện tại dùng tham số reset chung
được datasheet mô tả: mode=00, PAN=FFFF, channel=00, khung đầy đủ
`55 07 00 04 00 FF FF 00 04`. Lệnh reset không phải lệnh chọn mạng đích.

Sau ACK rời mạng, chờ 1000ms trước reset; sau reset/boot chờ trước khi đặt cấu hình.
PANID đích vẫn được đặt bằng 00/08 với byte `26 20`, channel bằng 00/06 với byte
`02 13`. Không thay đổi mục tiêu CH19 decimal / PAN2026.

Test mô phỏng nay từ chối reset sai tham số bằng FF thay vì chấp nhận vô điều kiện;
test lỗi giữ đúng mã lệnh/bước; test luồng bình thường kiểm tra 4 setter sau reset.
Đây là kiểm tra phần mềm; chưa có kết quả hardware cho bản sửa này.
