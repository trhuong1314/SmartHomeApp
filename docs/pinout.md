# Pinout vật lý đọc từ schematic

> Cập nhật 30/10/2026: người dùng đã bỏ board/board_pins.h. Mapping trong code được đặt tại từng driver, dùng chung bare-metal/RTOS. Các đoạn nói về header bên dưới là lịch sử; không dùng chúng để tạo lại file. Các mapping cũ chưa chốt không tự trở thành quyết định triển khai. LED hiện dùng PB12, active-low.

## Bảng hiện hành — cập nhật C1–C7 ngày 15/12/2026

Nguồn: xác nhận của người dùng ngày 11/12. Có một SG90, được chọn PB8/PB9;
một quạt hút, được chọn PB14/PB15; các cảm biến giữ mapping cũ, bỏ DS3231.
Phương án chọn dưới đây chưa phải xác nhận dây đã cắm hoặc kiểm chứng điện.
Các phần ngày 29/10 và 28/10 phía sau là lịch sử; khi mâu thuẫn dùng bảng này.
Đã cập nhật mapping trong driver ngày 11/12/2026; chưa kiểm chứng trên PCB.

| Chức năng | Chân / header | Tài nguyên / quyết định |
|---|---|---|
| LED | PB12 | GPIO, active-low |
| CN3.2 | PA11 | Không sử dụng, không gán lại chức năng |
| Keypad (đã thay bằng RFID) | PA0–PA7 / H3 | PA0–PA3 nhóm quét, PA4–PA7 nhóm đọc; đối chiếu R/C và keymap theo dây thật |
| DHT11 | PB0 / CN8.1 | Đường dữ liệu riêng, không dùng PA4 |
| MQ-2 AO | PB1 / CN8.2 | ADC1_IN9; phải kiểm chứng điện áp trước nối |
| BH1750 | PB6 SCL, PB7 SDA / H2.1–2 | I2C1, giữ mapping cũ |
| [LCD 1602](driver_lcd2004_theory.md) | PB10 SCL / CN9.1, PB11 SDA / CN9.2 | I2C2 100 kHz, thử 0x27 rồi 0x3F. Chưa xác minh IC và dây backpack |
| Bluetooth | PA9 TX, PA10 RX / CN7 | USART1; không trộn log tùy ý vào giao thức app |
| Một servo SG90 | PB8 / H2.3 | Chọn TIM4_CH3; PB9/H2.4 chưa sử dụng |
| Còi | PB13 | Qua tầng transistor; loại còi/cực tính còn kiểm chứng |
| Một quạt hút gas | PB14 / CN2 | Chọn GPIO bật/tắt; PB15/CN6 chưa sử dụng |
| Rèm ULN2003 | H4: 1=PB5, 2=PB4, 3=PB3, 4=PA15 | Nhóm chân đã xác nhận; chưa suy ra dây IN1–IN4 từ thứ tự hình |
| SWD | PA13, PA14 | C4 tắt JTAG, giữ SWD. PB3 dùng cho H4, không dùng SWO |
| Rèm vòng hở | H4 và TIM2 | Mốc thủ công, hành trình 2000 nửa bước |
| DS3231 | Không dùng | Đã bỏ khỏi phạm vi |

### CN3 không còn dùng cho rèm

Schematic cũ vẫn thể hiện PA11. Firmware hiện tại dùng [mốc thủ công](module_curtain_control_theory.md).

### Tài nguyên và quyền sở hữu

- HSI/HCLK/PCLK1/PCLK2 hiện giữ 8 MHz theo startup; không tự bật HSE/PLL.
- ADC1 cho MQ-2; USART1 cho Bluetooth; I2C1 cho BH1750; I2C2 cho màn hình.
- TIM4 dành servo 50 Hz. Không remap I2C1 sang PB8/PB9; giữ PB6/PB7.
- TIM1 chưa dùng sau khi chuyển servo khỏi PA8.
- [C4](driver_stepper_tim_theory.md) đã cấu hình PB5, PB4, PB3 và PA15 push-pull 2 MHz, mức thấp sau init. Chưa kiểm chứng PCB hoặc thứ tự dây IN1–IN4.
- TIM2 dành cho [rèm](module_curtain_control_theory.md), nhịp 5 ms. Chỉ bật khi nhận lệnh hợp lệ sau khi cấu hình dây và hành trình. TIM3_CH3 thu cạnh PB0, CH1 compare nội bộ cho START và timeout, không xuất PA6.
- DWT đo hiệu năng, đã sửa quay vòng. DHT11 dùng TIM3.
- SysTick: tick ứng dụng ở non-RTOS, tick kernel ở RTOS; không có hai chủ sở hữu.
- DMA chưa phân công. Một nơi quản lý mỗi bus; cảm biến không tự reset bus dùng chung.
- PA8, PA12, PB9 chưa phân công chức năng mới. PB15 có tầng tải CN6 nên không
  coi là chân GPIO trống để tùy ý nối cảm biến. PB2 liên quan BOOT1, giữ nguyên.

### Mapping đã áp dụng và phạm vi kiểm chứng ngày 11/12/2026

1. `drivers/dht11.c`: PB0, clock GPIOB, CRL chân 0; API trả hai giá trị uint8_t.
2. `drivers/servo.c`: PB8/TIM4_CH3, clock APB1, CCMR2/CCR3; không dùng MOE.
   PSC=7, ARR=19999 với timer 8 MHz; UG nạp cấu hình trước khi chạy.
   S2 dùng xung thử 1000 µs để khóa và 1500 µs để mở. Cần hiệu chỉnh cơ khí.
3. `drivers/alarm_io.c`: quạt PB14, còi PB13; giữ giả định active-high.
4. `drivers/i2c.c`: API hiện cố định I2C1/PB6/PB7 phục vụ BH1750.
   I2C2/PB10/PB11 dành màn hình, chưa có driver riêng; không remap I2C1.
5. Đồng bộ `timebase_us_*`, `i2c_init`, `bh1750_start_measure`, độ dài I2C uint16_t;
   sửa tên tham số gas `sample_valid` (true là hợp lệ), lỗi cú pháp main và
   phép so sánh trạng thái cửa (== thay cho phép gán =).

Đã build lại tất cả source non-RTOS bằng GCC C99 với `-Werror -pedantic-errors`:
không lỗi/cảnh báo, sinh ELF/HEX/BIN. Test PC `button_input` đã PASS; test này chỉ
kiểm tra logic nút, không kiểm chứng các driver cảm biến hay servo.

Giữ nguyên cấu trúc driver/module và super-loop. Cùng mapping áp dụng cho RTOS,
nhưng ứng dụng/kernel RTOS chưa triển khai, chưa build RTOS. Timeout I2C còn phụ
thuộc timebase của ứng dụng; phải giải quyết khi tích hợp RTOS.

Ngày 13/12 đã sửa I2C và BH1750, build non-RTOS và kiểm tra luồng xử lý trên PC.
Còn phải đo bus và thử phục hồi trên PCB. DHT11 đã chuyển sang TIM3, cần đo timing. Các mục khác còn mở gồm quét/debounce keypad và phân biệt ký tự '0' với không có phím; gas
warm-up, độ mới của mẫu và hysteresis. Build thành công không xác nhận các phần
này hoạt động đúng. Không thay kiến trúc lớn trong bước đồng bộ mapping/API.

## Lịch sử mapping ngày 29/10/2026

### Đối chiếu riêng đầu vào nút ngày 29/11/2026

Đã xem lại trực tiếp `hardware/shcematic_1.jfif` và `hardware/schematic_2.jfif`.
Ảnh 1: CN3.1 nối 3V3_DC, CN3.2 nối PA11; R12 ghi 1 kΩ kéo PA11 xuống GND.
SW2 nối NRST xuống GND là nút reset; SW1 là công tắc nguồn, không phải nút GPIO.
Ảnh 2 không bổ sung nút GPIO hoặc công tắc hành trình có tên rõ ràng.
Suy luận cho bài EXTI: có thể nối nút thường hở vào CN3 để tạo đầu vào PA11
active-high, EXTI11, IRQ nhóm EXTI15_10. Đây là đề xuất sử dụng header, không
phải bằng chứng nút đã lắp; kiểm tra PCB, mức nghỉ/nhấn và dây ngoài trước chạy.
Các mapping chức năng khác trong bảng lịch sử dưới đây không được xác nhận lại
trong lần đối chiếu này.

Phần này thay thế trạng thái “chưa chốt module” trong ghi chép 28/10 bên dưới. Nguồn mới là Sheet1 của workbook hiện có trong `outputs/01a1804f-plan`. Chưa thay đổi workbook hoặc hardware trong lần cập nhật này.

| Chức năng | Mapping đang dùng trong header |
|---|---|
| Keypad | R1–R4 = PA4–PA7 (input); C1–C4 = PA0–PA3 (output) |
| Servo | PA8, TIM1_CH1; phải xét MOE khi viết PWM |
| DHT | PB0; loại DHT11/DHT22 còn chốt theo linh kiện |
| BH1750 + DS3231 | PB6 SCL / PB7 SDA, I2C1 |
| LCD/OLED | PB10 SCL / PB11 SDA, **I2C2**, khác nhãn I2C1 đang ghi trong sheet |
| Bluetooth | PA9 TX MCU → RX module; PA10 RX MCU ← TX module, USART1 |
| Còi / quạt hút | PB13 / PB14, đối chiếu đường nối trên schematic; chưa chốt cực tính tải |
| MQ-2 AO | PB1 tại CN8.2, ADC1_IN9; đã đổi theo yêu cầu người dùng |
| Động cơ bước | Dự kiến 28BYJ-48 + ULN2003; đã bỏ alias STEP/DIR, chưa chốt IN1–IN4 |

MQ-2 đã đổi từ PA11 sang **PB1/ADC1_IN9** theo yêu cầu người dùng ngày 29/10. PB1 là chân ADC còn trống trong mapping hiện tại (PA0–PA7 dùng keypad, PB0 dùng DHT). AO cần có mức áp phù hợp trước nối ADC; mapping hợp lệ không đồng nghĩa phần điện đã được xác minh. LIMIT vẫn chưa có chân, không được dùng lại PB1. Quạt làm mát chưa có chân PWM. Người dùng cho biết dường như motor là 28BYJ-48 + ULN2003: giữ trạng thái dự kiến và chưa gán IN1–IN4. Có thể cân nhắc H4 (PB5/PB4/PB3/PA15), nhưng cần chốt dây và giải phóng JTAG nếu sử dụng; chưa áp dụng phương án đó vào header.

Các alias chức năng dùng lại macro chân vật lý, dùng chung cho bare-metal/RTOS. Chốt SYSCLK/PCLK, timeout, tần số PWM và hành vi module theo từng bước triển khai. Bảng GPIO/AFIO trong datasheet và RM0008 là căn cứ trước khi cấu hình ngoại vi.

## Bằng chứng vật lý ngày 28/10/2026

Cập nhật 28/10/2026. Nguồn: `hardware/shcematic_1.jfif` và `hardware/schematic_2.jfif`. Người dùng xác nhận **chưa chốt module vào header**. Đây là bản chép đường nối từ ảnh, chưa phải kết quả xuất netlist, đối chiếu layout hoặc đo thông mạch.

`firmware/board/board_pins.h` là bảng cấu hình chung cho bare-metal và FreeRTOS. File chỉ định nghĩa cổng, chỉ số GPIO, bit mask và số chân vỏ LQFP48; không ghi thanh ghi, không chứa driver, ISR hay state machine. `PIN` là 0–15; `MASK` là `1UL << PIN`; `LQFP48_PIN` là số chân vật lý của MCU.

| Header/khối | Số chân hoặc đường điều khiển | GPIO / đường nối |
|---|---|---|
| SWD | SWDIO / SWCLK | PA13 / PA14, giữ cho nạp và debug |
| H2 | 1, 2, 3, 4 | PB6, PB7, PB8, PB9 |
| H3 | 1 đến 8 | PA0 đến PA7 |
| H4 | **1, 2, 3, 4** | **PB5, PB4, PB3, PA15** |
| CN9 | 1, 2 | PB10, PB11 |
| CN7 | 1=TX, 2=RX | PA9, PA10; hướng TX/RX tính từ MCU |
| CN4 | 1, 2 | PA8, PA12 |
| CN8 | 1, 2 | PB0, PB1 |
| CN3 | 1, 2 | 3V3, PA11; R12 ghi 1 kΩ kéo PA11 xuống GND |
| LED3 | Qua R6 lên 3V3 | PB12 kéo thấp để sáng |
| Còi/loa | PB13 qua R11 vào transistor | Chưa xác định mã transistor, active/passive và dòng tải |
| CN2 | PB14 qua R4 vào transistor | CN2.1 ở phía tải, CN2.2 = GND; không phải header GPIO trực tiếp |
| CN6 | PB15 qua R18 vào Q4 | CN6.1 ở phía tải, CN6.2 = GND; ảnh ghi MOTOR, chưa chốt loại motor |
| BOOT1 | R10 10 kΩ kéo xuống | PB2; không sử dụng như chân báo động theo pinout cũ |

Số chân H4 được chép theo **con số in bên chân symbol**, không theo thứ tự trên xuống. Ảnh thể hiện từ trên xuống PB3/chân 3, PB4/chân 2, PB5/chân 1, PA15/chân 4. Cần đối chiếu footprint và chiều cắm thật.

## Clock và chân debug

- X1 được ghi **8 MHz**. `BOARD_HSE_HZ` chỉ phản ánh nhãn này, không đặt SYSCLK/PCLK hoặc bảo đảm thạch anh đã dao động đúng.
- PA15, PB3, PB4 có vai trò JTAG khi reset. Nếu sử dụng chúng qua H4, người dùng cần đọc phần **General-purpose and alternate-function I/Os** và **Debug support** của RM0008, đặc biệt `RCC_APB2ENR.AFIOEN` và `AFIO_MAPR.SWJ_CFG`. Giải phóng JTAG nhưng giữ SWD; không tự tắt cả cổng debug.
- PA8 có chức năng TIM1_CH1 theo datasheet, nhưng chưa được gán servo. Nếu nhóm chọn dùng PWM ở đây, đọc phần **Advanced-control timer (TIM1)**, gồm `BDTR.MOE`.
- TX/RX trên CN7 khớp PA9/PA10, khả năng USART1 mặc định; chưa quyết định CN7 dành cho Bluetooth hay debug. Công thức baud phụ thuộc PCLK2 đã cấu hình.

## Điểm cần kiểm tra trước nghiệm thu tải

Ảnh thể hiện R3, R8 và R17 đều ghi **1 kΩ**, nối từ 5VDC tới phía collector của transistor; phía emitter đi tới tải, đầu còn lại của tải nối GND. Đây là nhận xét về đường nối trên ảnh, cần đối chiếu mã transistor và netlist để xác nhận.

Nếu mạch thực đúng như hình và không có đường cấp khác, riêng điện trở nối tiếp đã giới hạn dòng đường 5 V này ở mức không quá khoảng `5 V / 1 kΩ = 5 mA`; sụt áp transistor và tải còn làm dòng thấp hơn. Không thể xem CN6 là nguồn motor 5 V đã được kiểm chứng. Chưa thấy diode bảo vệ tải cảm trong phần ảnh này.

Người dùng cần xác minh R3/R8/R17 là giá trị thực hay lỗi ghi schematic, chân C/B/E, mã transistor, dòng tải yêu cầu, điện áp khi có tải và bảo vệ tải cảm. Không sửa `hardware/` hoặc tự đổi topology trong phiên này. Rủi ro được thêm vào kế hoạch dưới mã R12.

## Chưa được suy ra từ ảnh

- Chưa có gán chính thức keypad, servo, DHT, MQ-2, I2C, limit switch hoặc quạt vào các header.
- Chưa thấy ULN2003 hoặc A4988 trong hai ảnh; H4 có 4 tín hiệu không tự chứng minh đó là cổng ULN2003.
- Pinout cũ dùng PB12–PB15 cho keypad không còn phù hợp với đường nối LED/còi/tầng tải đang thấy.
- Chưa xác nhận loại bộ nguồn U1/U2, transistor, dòng tải, địa chỉ I2C, điện áp AO MQ-2 hay diode ngoài ảnh.
- Chưa chốt timer/kênh/EXTI, tần số CPU và cực tính các cơ cấu. Header không cung cấp alias chức năng cho những mục này.

Sau khi có mapping module và netlist, bổ sung alias chức năng vào chính `board_pins.h`; cả hai bản ứng dụng dùng chung file này. Không sao chép bảng chân vào từng driver.

## Nguồn kiểm chứng

- [STM32F103x8/xB datasheet, Pinouts and pin description](https://www.st.com/resource/en/datasheet/stm32f103c8.pdf).
- [RM0008, GPIO/AFIO, RCC và Debug support](https://www.st.com/resource/de/reference_manual/cd00171190.pdf).
- SHA256 ảnh 1: `D3F328A349D6E0601D1C9DFD2A4F93EAD396564144787AEFDE4238920399FB9F`.
- SHA256 ảnh 2: `6B93027742BA9B448BA3592EC2D3C46B82E43D109CB7160B7C1BEC28DEB10185`.


## Cập nhật khóa RFID

RC522 cấu hình I²C dùng chung PB6/SCL và PB7/SDA với BH1750. STM32 không quét H3 nữa. Xem [sơ đồ đấu và đăng ký thẻ](door_rfid.md).
