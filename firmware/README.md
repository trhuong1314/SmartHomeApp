# Khởi động firmware STM32F103C8T6

Makefile dùng Windows PowerShell, `make`, `arm-none-eabi-gcc`. Không dùng HAL/LL/CubeMX. CMSIS, startup và linker đã được bổ sung theo yêu cầu ngày 30-10-2026; main vẫn do người học viết. Đọc [bài học startup/linker](../docs/startup_linker_guide.md). Thư mục rỗng có `.gitkeep` để Git lưu được cây thư mục. Chưa khởi tạo Git repository.

Theo quyết định ngày 30/10/2026, đã bỏ `board/board_pins.h`. Mapping chân được khai báo tại driver bằng tên bit CMSIS. Bài mẫu LED nằm trong `drivers/led.h` và `drivers/led.c`: PB12, active-low. Xem [hướng dẫn bài mẫu](../docs/led_cmsis_guide.md).

## File bạn tự bổ sung

- Đã có `startup/startup_stm32f103.c`: bảng vector, reset và handler mặc định, giữ HSI 8 MHz sau reset.
- Đã có `linker/stm32f103c8.ld`: bộ nhớ và section, dành 1 KiB MSP ở đỉnh RAM. Đây là file Makefile sử dụng; `linker/STM32F103C8T6.ld` là bản nháp được giữ nguyên.
- `app_baremetal/main.c`: chương trình LED bạn tự viết.
- Đã có `cmsis/`: 7 header cho GCC, cùng giấy phép và ghi chú nguồn. Không có system .c của ST; startup chưa gọi SystemInit/SystemCoreClockUpdate.

Mọi file `.c` trực tiếp trong startup/, drivers/, modules/ và app được chọn đều được build; `.S` trực tiếp trong startup/ cũng được hỗ trợ. Khi thêm thư mục source con, cần mở rộng danh sách nguồn trong Makefile. Không đặt code thử có main trong drivers/modules.

## Checklist 8 mục: startup và linker

1. **Vùng nhớ và entry:** FLASH bắt đầu 0x08000000 dài 64K; RAM bắt đầu 0x20000000 dài 20K. Entry là Reset_Handler. Đỉnh RAM/stack là 0x20005000, căn 8 byte. Gợi mở: vì sao stack ban đầu trỏ ngay sau byte RAM cuối?
2. **Bảng vector:** đặt section `.isr_vector` ở đầu FLASH và dùng KEEP để linker không loại bỏ. Phần tử đầu là MSP, phần tử thứ hai là Reset_Handler; tiếp theo đúng thứ tự exception Cortex-M3 và IRQ STM32F103 medium-density. Slot reserved giữ đúng vị trí. Gợi mở: MCU biết reset handler ở đâu khi chưa chạy một dòng C?
3. **Code và hằng:** `.text`, `.text.*`, `.rodata`, `.rodata.*` vào FLASH; căn section phù hợp, xử lý `.ARM.extab`/`.ARM.exidx` nếu toolchain sinh ra. Gợi mở: vì sao cần cả tên gốc và wildcard khi dùng `-ffunction-sections`?
4. **Dữ liệu có giá trị đầu:** `.data` chạy ở RAM nhưng ảnh khởi tạo nằm ở FLASH (`AT> FLASH` hoặc tương đương). Thống nhất symbol `_sidata` lấy bằng LOADADDR, `_sdata`, `_edata`. Gợi mở: khác biệt giữa địa chỉ nạp và địa chỉ chạy là gì?
5. **Dữ liệu zero:** `.bss`, `.bss.*`, COMMON ở RAM, thường NOLOAD; xuất `_sbss`, `_ebss`, căn 4 byte. Gợi mở: vì sao không cần lưu hàng nghìn byte zero vào file Flash?
6. **Reset khởi tạo RAM:** tự viết copy từ `_sidata` tới khoảng `_sdata.._edata`, rồi zero `_sbss.._ebss`, không ghi vượt biên. Chưa gọi hàm phụ thuộc biến toàn cục trước khi RAM sẵn sàng. Gợi mở: một biến global khởi tạo khác 0 sẽ sai thế nào nếu bỏ copy?
7. **Bàn giao cho chương trình:** chốt chính sách SystemInit. Bài đầu có thể giữ clock sau reset; nếu gọi SystemInit thì bạn phải định nghĩa nó, header CMSIS không có implementation. Gọi main sau khởi tạo cần thiết; nếu main trả về phải vào trạng thái dừng có chủ ý. Handler mặc định không phải vòng chờ ngoại vi; chỉ là điểm dừng lỗi để debug. Gợi mở: tại sao không cho luồng reset rơi qua cuối hàm?
8. **Stack và xác minh ELF:** dành ngân sách stack, kiểm tra `.data + .bss + vùng dành riêng` không chạm stack; viết ASSERT hoặc cơ chế giới hạn tương đương. Kiểm tra vector, symbol và map bằng objdump/nm. Khi thêm RTOS, thay đúng SVC/PendSV/SysTick, tránh định nghĩa trùng. Gợi mở: linker còn RAM trống đã chứng minh stack runtime không tràn chưa?

Không đưa section C++ constructors vào bài C99 nếu không dùng; nếu sau này thêm thư viện cần init array, phải bổ sung hợp đồng runtime tương ứng. Stack/heap budget của bạn phải thể hiện trong linker; Makefile không thay được kiểm tra đó.

## Bài GPIO/LED: tự viết từng bước

Đọc RM0008: **Reset and clock control (RCC)**; **General-purpose and alternate-function I/Os (GPIOs and AFIOs)**. Thanh ghi cần xem: RCC_APB2ENR/IOPBEN, GPIOB_CRH/MODE12/CNF12, GPIOB_BSRR/BS12/BR12. PB12 nằm trong CRH, không phải CRL.

Checklist cấu hình: bật clock GPIOB; đặt latch ở mức LED tắt trước khi chuyển output; thay đúng trường 4 bit của PB12 sang output push-pull; không ghi đè các chân khác; dùng BSRR/BRR để bật/tắt. LED active-low nên reset bit làm sáng, set bit làm tắt. BSRR cho phép ghi nguyên tử, tránh read-modify-write ODR khi có ISR cùng dùng cổng.

Khung trách nhiệm để bạn tự điền, không phải chương trình có sẵn:

```text
main:
  TODO: gọi phần khởi tạo GPIO PB12 do bạn viết
  TODO: khởi tạo mốc thời gian từ DWT/timer, ghi rõ clock thực
  TODO: lưu thời điểm đổi LED kế tiếp
  TODO: super-loop kiểm tra thời gian tới hạn rồi đổi LED và cập nhật mốc
```

Không dùng vòng lặp rỗng để tạo delay. Có thể dùng DWT/timer cho mốc thời gian; đọc tài liệu Cortex-M3/DWT, bật TRCENA và CYCCNT nếu chọn DWT. Chưa mặc định 72 MHz chỉ vì thạch anh ngoài là 8 MHz. Nếu thêm chờ cờ ngoại vi phải có timeout; super-loop chủ đích không phải polling chờ cờ vô hạn. Ban đầu chưa cần ISR/tick RTOS.

Mục tiêu quan sát: LED đổi trạng thái mỗi 500 ms (một chu kỳ sáng+tắt 1 s), đo lại bằng logic analyzer nếu có. Bạn tự nạp/đo. Một LED nháy chưa chứng minh tất cả nguồn và tầng công suất đúng.

## Build, test và nạp

Chạy từ firmware/:

```powershell
make APP=baremetal build
make APP=baremetal size
make test
make APP=baremetal flash-hint
make APP=baremetal clean
```

Output: `build/baremetal/firmware.elf`, `.hex`, `.bin`, `.map`. RTOS dùng `build/rtos/` riêng, không tái sử dụng object bare-metal. `clean` chỉ xóa build của APP được chọn, giữ build/host. Khi đổi cờ toolchain từ command line hoặc đổi phiên bản compiler, chạy clean rồi build lại.

Cờ chính: `-mcpu=cortex-m3 -mthumb -mfloat-abi=soft -std=c99 -Os -g3 -Wall -Wextra -ffunction-sections -fdata-sections`; linker `-nostartfiles -T linker/stm32f103c8.ld -Wl,--gc-sections`. Freestanding/fno-builtin tránh dựa vào runtime hosted trong startup. `nano.specs`/`nosys.specs` là runtime của GCC, không phải HAL; printf không tự xuất UART. Nếu dùng syscall/heap phải tự giải quyết sau, không dùng malloc trong bản bare-metal.

`make test` biên dịch mỗi tests/host/test_*.c bằng HOST_CC (mặc định gcc), mỗi file có main riêng. Dùng `HOST_SOURCES="modules/logic_a.c ..."` để link logic thuần; không link code thanh ghi MCU vào test PC. Chưa có test thì target in SKIP, không coi là PASS.

Ví dụ lệnh để **bạn tự chạy**, chỉ sau khi ELF build thành công:

```powershell
STM32_Programmer_CLI.exe -c port=SWD
STM32_Programmer_CLI.exe -c port=SWD -w "build/baremetal/firmware.elf" -v -rst
# Nếu chọn BIN thay ELF:
STM32_Programmer_CLI.exe -c port=SWD -w "build/baremetal/firmware.bin" 0x08000000 -v -rst
arm-none-eabi-objdump -h build/baremetal/firmware.elf
arm-none-eabi-objdump -s -j .isr_vector build/baremetal/firmware.elf
arm-none-eabi-nm -n build/baremetal/firmware.elf
```

Nếu CLI chưa nằm trong PATH, dùng `& 'đường dẫn thật/STM32_Programmer_CLI.exe' ...`; bản CubeIDE thường có executable dưới plugin cubeprogrammer. Không chạy lệnh nạp trong Makefile. Nối SWDIO/PA13, SWCLK/PA14, GND và tham chiếu điện áp đúng thiết bị; không cấp nguồn chồng từ nhiều nguồn.

Đường dẫn đã tìm thấy trên máy này (không gọi CLI trong phiên thiết lập):

```powershell
$programmer = 'C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.win32_2.2.500.202603051304\tools\bin\STM32_Programmer_CLI.exe'
& $programmer -c port=SWD -w 'build/baremetal/firmware.elf' -v -rst
```

## Dùng STM32CubeIDE

Giữ CubeIDE làm trình soạn thảo và debugger. Dùng dự án Makefile/existing code hoặc external builder trỏ tới thư mục firmware, lệnh `make APP=baremetal build`; không để managed builder sinh thêm startup/linker hoặc HAL. Cấu hình indexer với cmsis/, drivers/, modules/ và symbol STM32F103xB. Khi ELF tồn tại, cấu hình debug STM32 C/C++ Application trỏ đúng build/baremetal/firmware.elf. Tên mục menu tùy phiên bản; build ở terminal là nguồn kiểm chứng trước.

## LCD 1602 và FreeRTOS

Thư mục firmware hiện tại là D:/AI_Workspace/Projects/SmartHome/firmware. Workspace CubeIDE của dự án nằm tại ../.cubeide-workspace. Mã driver LCD 16×2 giữ tên lcd2004 để tương thích.

Build Targets trong CubeIDE đã có Build baremetal và Build RTOS. Mặc định Build Project vẫn chọn bare-metal. Có thể chạy `make APP=rtos build` để build riêng với kernel 11.1.0, không heap. Sau khi build cả hai bản, chạy `python tools/check_images.py` và `make test`.

[Xem lịch task và bộ nhớ](../docs/freertos_architecture.md) · [I2C2 tại CN9](../docs/driver_i2c2_theory.md) · [LCD](../docs/driver_lcd2004_theory.md) · [Bố cục](../docs/module_display_theory.md)

## Tài liệu gốc

- [RM0008: RCC, GPIO/AFIO, interrupt/vector](https://www.st.com/resource/de/reference_manual/cd00171190.pdf)
- [STM32F103x8/xB: memory map, pinout](https://www.st.com/resource/en/datasheet/stm32f103c8.pdf)
- [STM32CubeProgrammer: CLI](https://dev.st.com/stm32cube-docs/prog/2.23.0/en/docs/markup/CubeProg_Command_Lines.html)

## Khóa cửa RC522

[Xem sơ đồ đấu I²C, đăng ký UID và quy trình thử](../docs/door_rfid.md).
