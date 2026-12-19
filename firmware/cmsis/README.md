# Nguồn CMSIS

Sao chép nguyên bản từ STM32Cube_FW_F1_V1.8.7 đã cài trên máy, Drivers/CMSIS.
- Include/: core_cm3.h, cmsis_version.h, cmsis_compiler.h, cmsis_gcc.h, mpu_armv7.h.
- Device/ST/STM32F1xx/Include/: stm32f103xb.h, system_stm32f1xx.h.
- Giữ giấy phép LICENSE-ARM.txt và LICENSE-ST.txt; header giữ nguyên bản quyền.

Chỉ hỗ trợ GCC trong bộ header tối thiểu này. Không có HAL/LL, startup mẫu hoặc system .c của ST.
Include trực tiếp stm32f103xb.h. system_stm32f1xx.h chỉ khai báo API, không cung cấp implementation.
Startup hiện định nghĩa SystemCoreClock = 8000000 và không gọi SystemInit/SystemCoreClockUpdate.
Khi tự viết phần clock sau này, chuyển quyền sở hữu SystemCoreClock sang một file duy nhất và cập nhật giá trị khi đổi HCLK.
