# Đo lịch chạy FreeRTOS trên PCB SmartHome

## Nạp và thu dữ liệu trên máy nối PCB

1. Chuẩn bị ST-LINK, STM32CubeProgrammer và `STM32-FreeRTOS-Trace.bin`. Giữ sơ đồ đấu SWD của PCB. Cấp nguồn PCB như khi thử chức năng và nối chung GND với ST-LINK.
2. Mở CubeProgrammer. Chọn ST-LINK, SWD, Normal, SW reset và 100 kHz. Nạp file BIN vào `0x08000000` với Verify. Reset cho chương trình chạy rồi Disconnect. Đóng phiên debug CubeIDE nếu có.
3. Mở PowerShell trong thư mục sẽ lưu kết quả. Khai báo đường dẫn CLI. Điều chỉnh đường dẫn nếu cài ở thư mục khác.

   ```powershell
   $prog = 'C:\Program Files\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe'
   $addr = '0x20001D20'
   & $prog -c port=SWD mode=HOTPLUG freq=100 -r32 $addr 16
   ```

   Với BIN đóng gói, bốn word sau reset phải là `00000000 31544853 007A1200 00000000`. Magic hoặc clock sai thì kiểm tra lại file nạp và địa chỉ trước khi ghi RAM. Địa chỉ gắn với BIN này. Khi rebuild, tra symbol `runtime_trace` trong map hoặc bằng `arm-none-eabi-nm build/rtos-trace/firmware.elf`.

4. Đưa hệ thống vào trạng thái cần đo. Lần đầu để hệ thống chạy bình thường. Lần sau có thể cho rèm đang chạy hoặc tạo tải UART đều từ app rồi chụp trong lúc tải còn diễn ra.

   ```powershell
   & $prog -c port=SWD mode=HOTPLUG freq=100 -w32 $addr 0x00000001
   Start-Sleep -Milliseconds 500
   & $prog -c port=SWD mode=HOTPLUG freq=100 -r32 $addr 16
   ```

   Khi đầy 256 sự kiện, header phải là `00000002 31544853 007A1200 00000100`. Nếu vẫn là 1, đọc lại sau một giây. Nếu liên tục không đầy, kiểm tra firmware có đang chạy bình thường. Dùng Hot Plug ở mọi lần đọc và kích hoạt để tránh reset. Word đầu có thể đã thành 2 trước lúc CLI đọc lại.

5. Xuất đúng 2064 byte từ RAM. Chọn tên khác cho mỗi kịch bản.

   ```powershell
   & $prog -c port=SWD mode=HOTPLUG freq=100 -u $addr 2064 trace_idle.bin
   (Get-Item -LiteralPath ./trace_idle.bin).Length
   ```

6. Gửi file RAM `trace_idle.bin` và các file tương tự, kèm kịch bản, ngoại vi đã cắm, trạng thái tải, và SHA-256 của BIN firmware nếu đã build lại. Nhóm có thể lặp bước 4–5 sau khi lưu lượt cũ. Tránh bấm reset hoặc ngắt nguồn trước khi lưu. Một lượt chỉ ghi một cửa sổ ngắn sau trigger, nên thao tác tay sau khi kích hoạt có thể xảy ra ngoài cửa sổ. Muốn đo lúc mở cửa, phối hợp kích hoạt trace và bấm Mở cửa trên app trong lúc rèm đang chạy.

## Dựng đồ thị trên máy nhận

Cần Python 3. Script dùng thư viện chuẩn.

```powershell
python .\plot_trace.py .\trace_idle.bin --output .\lich_idle
```

Mở `lich_idle.svg` bằng trình duyệt. File CSV chứa thời điểm theo µs, loại sự kiện và tên task. Mỗi vạch bắt đầu khi scheduler chọn task và kết thúc ở lần chọn kế tiếp. Hai dấu tam giác ghi thời điểm vào và ra khỏi `poll()`. Script bỏ phần đầu và cuối chưa có đủ mốc chuyển task để tạo một đoạn kín.

Khoảng giữa hai dấu poll là thời gian trôi qua, có thể gồm chờ mutex, ngắt và thời gian task khác chạy. Thời gian của các đoạn scheduler chọn một task vẫn gồm ISR xen vào. Bản đo giữ clock lõi khi Idle bằng cách bỏ WFI và có chi phí ghi trace. Khi báo cáo, ghi rõ đây là kết quả của bản instrumented. Thời gian lớn nhất quan sát được thuộc các kịch bản đã thử.

## Build lại

Từ thư mục firmware chạy `make APP=rtos TRACE=1 build`. Các file BIN, ELF và MAP nằm trong `build/rtos-trace`. Bản thường dùng `make APP=rtos build`. Mỗi sự kiện chứa DWT CYCCNT và mã task/sự kiện. Python trừ mốc theo số 32 bit để xử lý quay vòng. RTC, app Android và ESP32 không tham gia thu trace.
