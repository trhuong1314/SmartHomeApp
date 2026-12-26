# Build dùng PowerShell trên Windows; không sinh mã HAL/CubeMX.
SHELL := powershell.exe
.SHELLFLAGS := -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command
.DEFAULT_GOAL := build
.DELETE_ON_ERROR:

APP ?= baremetal
ifeq ($(filter $(APP),baremetal rtos),)
$(error APP must be baremetal or rtos)
endif
ifneq ($(words $(APP)),1)
$(error Select exactly one APP)
endif

PREFIX ?= arm-none-eabi-
CC := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
SIZE := $(PREFIX)size
HOST_CC ?= gcc
BUILD_DIR := build/$(APP)
ifeq ($(TRACE),1)
ifneq ($(APP),rtos)
$(error TRACE=1 requires APP=rtos)
endif
BUILD_DIR := build/rtos-trace
endif
TARGET := $(BUILD_DIR)/firmware
LINKER_SCRIPT := linker/stm32f103c8.ld
CMSIS_DIR ?= cmsis
FREERTOS_DIR ?= third_party/freertos
# Đặt none nếu ứng dụng RTOS chỉ cấp phát tĩnh.
FREERTOS_HEAP ?= none

CPU_FLAGS := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft
CPPFLAGS := -DSTM32F103xB -I"$(CMSIS_DIR)" -Idrivers -Imodules -Iapp_$(APP)
ifeq ($(TRACE),1)
CPPFLAGS += -DSMART_HOME_TRACE
endif
CFLAGS := $(CPU_FLAGS) -std=c99 -Os -g3 -Wall -Wextra -Wshadow \
          -ffreestanding -fno-common -fno-builtin -ffunction-sections -fdata-sections
ASFLAGS := $(CPU_FLAGS) -g3
LDFLAGS := $(CPU_FLAGS) -nostartfiles --specs=nano.specs --specs=nosys.specs \
           "-T$(LINKER_SCRIPT)" "-Wl,--gc-sections,-Map=$(TARGET).map,--cref" \
           "-Wl,--print-memory-usage"
# Có thể bổ sung cờ từ dòng lệnh mà không thay các cờ bắt buộc.
EXTRA_CFLAGS ?=
EXTRA_LDFLAGS ?=
LDLIBS ?=

# Driver/module là cùng tập file cho hai bản. Chỉ chọn một thư mục app.
# Giữ nguồn RC522/keypad/LCD cũ để khôi phục sau. Bản demo dùng OLED 0.96".
COMMON_SOURCES := $(filter-out drivers/rc522.c drivers/keypad.c drivers/lcd2004.c modules/keypad_lock.c,$(wildcard startup/*.c drivers/*.c modules/*.c))
# main2.c la chuong trinh test LCD doc lap dung Keil.
APP_SOURCES := $(filter-out app_baremetal/main2.c,$(wildcard app_$(APP)/*.c))
ASM_SOURCES := $(wildcard startup/*.S)
RTOS_SOURCES :=
ifeq ($(APP),rtos)
# Dùng chung các hàm phục vụ ngoại vi, tách main, tick và lịch chạy.
APP_SOURCES += $(addprefix app_baremetal/,app_curtain.c app_door.c app_environment.c app_gas.c app_local.c app_uart.c)
CPPFLAGS += -DAPP_FREERTOS -Iapp_baremetal -I"$(FREERTOS_DIR)/include" -I"$(FREERTOS_DIR)/portable/GCC/ARM_CM3"
RTOS_SOURCES := $(addprefix $(FREERTOS_DIR)/,tasks.c queue.c list.c timers.c event_groups.c stream_buffer.c portable/GCC/ARM_CM3/port.c)
ifneq ($(FREERTOS_HEAP),none)
RTOS_SOURCES += $(FREERTOS_DIR)/portable/MemMang/heap_$(FREERTOS_HEAP).c
endif
endif
# Chỉ thêm file đang có; check-inputs báo thiếu kernel trước biên dịch.
C_SOURCES := $(COMMON_SOURCES) $(APP_SOURCES) $(wildcard $(RTOS_SOURCES))
OBJECTS := $(addprefix $(BUILD_DIR)/,$(C_SOURCES:.c=.o) $(ASM_SOURCES:.S=.o))
DEPS := $(OBJECTS:.o=.d)

.PHONY: build size clean test flash-hint check-inputs prepare prepare-host
build: $(TARGET).elf $(TARGET).hex $(TARGET).bin

check-inputs:
	@& './tools/build_support.ps1' -Action check -App '$(APP)' -CmsisDir '$(CMSIS_DIR)' -FreeRtosDir '$(FREERTOS_DIR)' -Heap '$(FREERTOS_HEAP)'

prepare:
	@& './tools/build_support.ps1' -Action prepare -App '$(APP)'

$(BUILD_DIR)/%.o: %.c Makefile | check-inputs prepare
	@New-Item -ItemType Directory -Force -Path '$(@D)' | Out-Null
	$(CC) $(CPPFLAGS) $(CFLAGS) $(EXTRA_CFLAGS) -MMD -MP -MF "$(@:.o=.d)" -c "$<" -o "$@"

$(BUILD_DIR)/%.o: %.S Makefile | check-inputs prepare
	@New-Item -ItemType Directory -Force -Path '$(@D)' | Out-Null
	$(CC) $(CPPFLAGS) $(ASFLAGS) -MMD -MP -MF "$(@:.o=.d)" -c "$<" -o "$@"

$(TARGET).elf: $(OBJECTS) $(wildcard $(LINKER_SCRIPT)) Makefile | check-inputs prepare
	$(CC) $(OBJECTS) $(LDFLAGS) $(EXTRA_LDFLAGS) $(LDLIBS) -o "$@"

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex "$<" "$@"

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary "$<" "$@"

size: $(TARGET).elf
	$(SIZE) "$<"
	$(SIZE) -A "$<"

clean:
	@& './tools/build_support.ps1' -Action clean -App '$(APP)'

# Mỗi test_*.c có main riêng; chỉ link logic thuần qua HOST_SOURCES.
HOST_SOURCES ?=
HOST_CFLAGS ?= -std=c99 -O0 -g -Wall -Wextra
HOST_TESTS := $(wildcard tests/host/test_*.c)
HOST_BINS := $(patsubst tests/host/%.c,build/host/%.exe,$(HOST_TESTS))
prepare-host:
	@New-Item -ItemType Directory -Force -Path 'build/host' | Out-Null
# Vòng điều phối thật, thay phần cứng bằng các hàm giả trong test.
LOOP_SRC := app_baremetal/app_loop.c app_baremetal/app_environment.c app_baremetal/app_gas.c modules/gas_alarm.c
build/host/test_app_loop.exe: tests/host/test_app_loop.c $(LOOP_SRC) app_baremetal/app.h $(wildcard drivers/*.h modules/*.h) Makefile | prepare-host
	$(HOST_CC) $(HOST_CFLAGS) -Idrivers -Imodules -Iapp_baremetal "$<" $(LOOP_SRC) -o "$@"
# Test dùng thanh ghi giả và include trực tiếp hai file C để kiểm tra nội trạng.
build/host/test_curtain.exe: tests/host/test_curtain.c modules/curtain_control.c modules/curtain_control.h tests/host/mock_stepper.h drivers/stepper_tim.c drivers/stepper_tim.h drivers/stepper_phase.h app_baremetal/app_curtain.c app_baremetal/app.h drivers/clock_ms.h $(HOST_SOURCES) Makefile | prepare-host
	$(HOST_CC) $(HOST_CFLAGS) -isystem cmsis -Idrivers -Imodules "$<" $(HOST_SOURCES) -o "$@"
build/host/test_stepper_gpio.exe: tests/host/test_stepper_gpio.c tests/host/mock_stepper.h drivers/stepper_tim.c drivers/stepper_tim.h drivers/stepper_phase.h cmsis/stm32f103xb.h Makefile | prepare-host
	$(HOST_CC) $(HOST_CFLAGS) -isystem cmsis -Idrivers "$<" -o "$@"
build/host/test_bluetooth.exe: tests/host/test_bluetooth.c app_baremetal/app_uart.c app_baremetal/app.h modules/bt_protocol.c $(wildcard drivers/*.h modules/*.h) Makefile | prepare-host
	$(HOST_CC) $(HOST_CFLAGS) -Idrivers -Imodules -Iapp_baremetal "$<" modules/bt_protocol.c -o "$@"
build/host/test_lcd.exe: tests/host/test_lcd.c drivers/oled_ssd1306.c modules/display.c drivers/oled_ssd1306.h drivers/i2c2.h modules/display.h modules/bt_protocol.h Makefile | prepare-host
	$(HOST_CC) $(HOST_CFLAGS) -Idrivers -Imodules "$<" drivers/oled_ssd1306.c modules/display.c -o "$@"
build/host/test_i2c2.exe: tests/host/test_i2c2.c drivers/i2c2.c drivers/i2c2.h drivers/clock_ms.h Makefile | prepare-host
	$(HOST_CC) $(HOST_CFLAGS) -isystem cmsis -Idrivers "$<" -o "$@"
build/host/%.exe: tests/host/%.c $(HOST_SOURCES) Makefile | prepare-host
	$(HOST_CC) $(HOST_CFLAGS) -Idrivers -Imodules -MMD -MP "$<" $(HOST_SOURCES) -o "$@"
test: $(HOST_BINS)
	@& './tools/build_support.ps1' -Action test -App '$(APP)'

flash-hint:
	@& './tools/build_support.ps1' -Action flash-hint -App '$(APP)'

-include $(DEPS) $(filter-out build/host/test_curtain.d,$(HOST_BINS:.exe=.d))



