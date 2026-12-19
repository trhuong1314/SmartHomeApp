# Smart Home • Nạp ESP32 bằng Arduino IDE

Bản này dùng cho ESP32-WROOM-32 / DevKit V1. STM32F103C8T6 chạy firmware Smart Home đã nạp sẵn. Điện thoại dùng SmartHome Wi-Fi 1.1. ESP32 chỉ chuyển bản tin hai chiều. Không cần cài ESP-IDF, VS Code, Node.js hay Android Studio để nạp ESP32 và cài APK có sẵn.

## 1. Tải và mở sketch

- Trên GitHub chọn **Code → Download ZIP** và giải nén. Nếu nhận gói Arduino riêng, giải nén gói đó.
- Giữ nguyên thư mục **SmartHomeBridge** có cả bốn file. Mở [SmartHomeBridge.ino](SmartHomeBridge/SmartHomeBridge.ino) bằng Arduino IDE 2. Không chép riêng file .ino.
- Trong **File → Preferences → Additional Boards Manager URLs** thêm URL chính thức sau, giữ lại các URL khác nếu đã có.

~~~
https://espressif.github.io/arduino-esp32/package_esp32_index.json
~~~

- Vào **Tools → Board → Boards Manager**, tìm **esp32 by Espressif Systems**, chọn **3.3.5** rồi Install. WiFi, Preferences và esp_http_server đi kèm gói board. Không cần cài thư viện WebSocket riêng.
- Chọn **Tools → Board → esp32 → ESP32 Dev Module**. Chọn Flash Size **4MB (32Mb)** với DevKit có Flash 4 MB, Partition Scheme **Default 4MB with spiffs**, Upload Speed **115200**. Để **Erase All Flash Before Sketch Upload** ở **Disabled** để giữ khóa Wi-Fi trong NVS. Kiểm tra đúng loại chip và dung lượng của board.
- Cắm cáp USB truyền dữ liệu, chọn **Tools → Port** đúng cổng của board. Bấm **Verify** rồi **Upload**. Nếu kẹt ở Connecting, giữ BOOT, nhấn thả EN rồi nhả BOOT khi bắt đầu ghi. Upload ghi đè chương trình cũ của ESP32.
- Mở **Serial Monitor** ở **115200 baud**, nhấn EN. Ghi lại mật khẩu từ dòng Wi-Fi password. Mỗi board sinh mật khẩu riêng khi chưa có khóa trong NVS. Mật khẩu hiện lại trên USB sau reset, tránh chia sẻ log có chứa mật khẩu.

Xem [hướng dẫn Arduino-ESP32 của Espressif](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html).

## 2. Đấu nối

Tắt cả hai nguồn trước khi đổi dây. Tháo HC-05 khỏi CN7. Cấp nguồn cho ESP32 qua USB, cấp nguồn riêng cho PCB. Chỉ nối ba dây dưới đây, hai đầu dùng tín hiệu 3,3 V.

| STM32 | ESP32-WROOM-32 |
|---|---|
| CN7.1 / PA9 TX | GPIO16 / RX2 |
| CN7.2 / PA10 RX | GPIO17 / TX2 |
| GND | GND |

UART2 chạy 9600 baud, 8N1. Cổng USB dùng UART0 riêng, 115200 baud. Nếu đổi dây TX/RX, hãy ngắt nguồn trước.

## 3. Dùng điện thoại Android

1. Cài SmartHome-WiFi-1.1.apk do nhóm cung cấp riêng. Bản APK có nút KẾT NỐI HC-05/06 là bản cũ.
2. Mở Wi-Fi, chọn **SmartHome-STM32**, nhập mật khẩu lấy từ Serial Monitor. Chọn giữ kết nối khi điện thoại báo không có Internet. ESP32 chỉ nhận một điện thoại cùng lúc.
3. Nhấn **KẾT NỐI ESP32** trong SmartHomeApp. App dùng ws://192.168.4.1/ws với header X-SmartHome mang giá trị uart-v1. Header chỉ nhận diện giao thức. Giới hạn truy cập dựa trên Wi-Fi WPA2, không mở cổng ra Internet.
4. Nếu chỉ cắm USB ESP32, app sẽ hiện **Đã nối ESP32 · Chờ UART**. Đó là kết quả mong đợi khi chưa có STM32.
5. Khi nối PCB, app phải hiện **STM32 đang gửi dữ liệu**. Kiểm tra số đo thay đổi khi che BH1750 nếu có gắn cảm biến.
6. Khi rèm đã dừng và có thể thoát chế độ tự động, nhấn **Dừng**. Xem Lịch sử có ACK CURTAIN:STOP để xác nhận cả chiều điện thoại → MCU. STATUS phát định kỳ chỉ chứng minh được chiều MCU → điện thoại. ACK xác nhận phần mềm nhận lệnh, cần quan sát cơ cấu thật để xác nhận chuyển động.
7. Thử ngắt và nối Wi-Fi khi cơ cấu đang đứng yên. App kết nối lại và gửi STATUS:GET. Lệnh đang chạy trên STM32 có thể tiếp tục khi điện thoại mất mạng.

## 4. Đọc log để tìm lỗi

| Dấu hiệu | Cần kiểm tra |
|---|---|
| Không có cổng COM | Cáp dữ liệu, driver USB–UART và đúng board |
| UART valid lines luôn bằng 0 | Nguồn STM32, PA9 → GPIO16, GND và firmware phát STATUS mỗi giây |
| WiFi stations bằng 0 | Điện thoại chưa vào mạng ESP32 |
| WiFi stations bằng 1 nhưng thiếu WebSocket connected | Kiểm tra APK 1.1, nhấn KẾT NỐI ESP32, kiểm tra điện thoại có tự chuyển sang mạng khác không |
| Có STATUS nhưng không có ACK khi dừng | Kiểm tra GPIO17 → PA10 |
| queue drops tăng | Kiểm tra chất lượng Wi-Fi. Hàng đợi hữu hạn, không tích lũy dữ liệu cũ |

## 5. Cấu trúc mã

- SmartHomeBridge.ino cấu hình USB, Serial2, Wi-Fi và NVS trong setup(). loop() ghép bản tin UART, giới hạn số byte xử lý mỗi lượt.
- protocol.h kiểm tra 13 lệnh, loại bỏ lệnh ngoài danh sách và bỏ dòng UART hỏng cho tới LF.
- Bridge.cpp nhận WebSocket, trả PONG tại chỗ và thêm LF trước khi chuyển lệnh tới STM32. Chỉ STM32 phát ACK. Tám vùng đệm cố định chuyển dữ liệu sang task HTTP, mỗi bản tin gắn với phiên kết nối hiện tại.
- Bridge.h là giao diện giữa sketch và phần WebSocket. Giữ cả bốn file cùng thư mục.
