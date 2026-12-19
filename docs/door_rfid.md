# Đổi keypad sang RC522 cho khóa cửa

Chip MFRC522 chọn I²C bằng chân cấu hình khi reset. Chỉ đấu theo bảng sau khi kiểm tra jumper hoặc cầu hàn của board. Mecsu mô tả chân MISO kiêm SCL và SS kiêm SDA. Nhãn SDA trên board RC522 cũng có thể chỉ chân SS khi board đang ở chế độ SPI.

| STM32 | RC522 ở chế độ I²C |
|---|---|
| H2.1 PB6 | SCL, thường ghi MISO |
| H2.2 PB7 | SDA, thường ghi SDA/SS |
| 3,3 V | 3,3 V |
| GND | GND chung |

BH1750 vẫn dùng I²C1 tại 0x23. RC522 mặc định 0x28 (địa chỉ 7 bit với EA=0 và ADR[2:0]=0). LCD vẫn dùng I²C2. Kiểm tra pull-up về 3,3 V, chân RST ở mức hoạt động theo sơ đồ module và cấp nguồn lại sau khi chọn giao tiếp. PA0–PA7 không còn được quét keypad. Servo vẫn PB8/TIM4 CH3.

## Luồng xử lý

RC522 phát trường RF và nhận phản hồi từ một thẻ ISO/IEC 14443-A. Driver dùng REQA, chống va chạm theo từng cấp UID và SELECT. Soát BCC và CRC_A của SAK trước khi báo UID 4/7/10 byte. Nếu có va chạm, sai khung hoặc lỗi bus, bỏ lượt đó. Driver không bận chờ phản hồi RF. I²C ở từng lượt vẫn chạy đồng bộ với timeout. Ở FreeRTOS task Light sở hữu I²C1 cho cả BH1750 và RC522. Mutex chung bảo vệ thay đổi trạng thái cửa với các task khác.

STM32 so UID với danh sách trong firmware/modules/door_cards.h. Danh sách ban đầu chỉ có dòng kết thúc, nên khóa giữ đóng. Thẻ hợp lệ cho servo mở 5 giây rồi tự khóa. Phải nhấc thẻ ra trước khi mở lần nữa. LCD và app vẫn lấy trạng thái khóa từ STM32. Wi-Fi có thể gửi LOCK:CLOSE. Mở cửa vẫn yêu cầu quét tại chỗ. Kiểm tra UID không đủ cho khóa cửa thật vì có thể sao chép UID.

## Thử trên bàn

1. Xác nhận chế độ I²C trên board và tháo tải cơ khí khỏi servo. Nạp bản bare-metal.
2. Dùng CubeIDE Expressions xem obs_reader_result, obs_reader_errors và obs_last_uid trong app_door.c. Sau lần chạm thẻ, xem UID đầy đủ trong bytes, chỉ lấy số byte length.
3. Thêm dòng UID vào door_cards.h trước dòng kết thúc. Ví dụ cú pháp (không phải thẻ được cấp quyền) {4, {0x12, 0x34, 0x56, 0x78}}.
4. Build và nạp lại. Thử thẻ đúng, thẻ khác, giữ thẻ trên đầu đọc quá 5 giây và rút đầu đọc khi cửa đang mở. Kiểm tra tự khóa và BH1750 vẫn cập nhật.
5. Sau khi ổn với bare-metal, lặp lại trên FreeRTOS và theo dõi số lần trễ lịch của task Light.

[NXP MFRC522, mục 8.1.1 và 8.1.4](https://www.nxp.com/docs/en/data-sheet/MFRC522.pdf). [Board RC522 trên Mecsu](https://mecsu.vn/ho-tro-ky-thuat/module-doc-rfid-rc522.65B).
