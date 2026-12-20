# ------------------------------------------------
# Makefile for STM32F103C8 (Blue Pill), arm-none-eabi-gcc
# Layout follows the one STM32CubeMX generates for the "Makefile" toolchain.
# ------------------------------------------------

######################################
# target
######################################
TARGET = firmware

######################################
# building variables
######################################
# debug build? (needed for GDB in Wokwi)
DEBUG = 1
# optimization
OPT = -Og

#######################################
# paths
#######################################
BUILD_DIR = build

######################################
# source
######################################
HAL = Drivers/STM32F1xx_HAL_Driver/Src

# C sources
C_SOURCES =  \
Core/Src/main.c \
Core/Src/stm32f1xx_it.c \
Core/Src/stm32f1xx_hal_msp.c \
Platform/bus_i2c_hal.c \
Middlewares/FreeRTOS/tasks.c \
Middlewares/FreeRTOS/queue.c \
Middlewares/FreeRTOS/list.c \
Middlewares/FreeRTOS/portable/GCC/ARM_CM3/port.c \
Middlewares/qpc/src/qep_hsm.c \
Middlewares/qpc/src/qep_msm.c \
Middlewares/qpc/src/qf_act.c \
Middlewares/qpc/src/qf_defer.c \
Middlewares/qpc/src/qf_dyn.c \
Middlewares/qpc/src/qf_mem.c \
Middlewares/qpc/src/qf_ps.c \
Middlewares/qpc/src/qf_qact.c \
Middlewares/qpc/src/qf_qeq.c \
Middlewares/qpc/src/qf_qmact.c \
Middlewares/qpc/src/qf_time.c \
Middlewares/qpc/ports/qf_port.c \
Platform/bus.c \
App/capture.c \
App/sensor.c \
App/controller.c \
App/logger.c \
App/console.c \
App/hog.c \
App/app_main.c \
Platform/bsp.c \
App/perfstat.c \
App/detect.c \
Devices/mpu6050.c \
Devices/bmp180.c \
App/incident.c \
$(HAL)/stm32f1xx_hal_gpio_ex.c \
$(HAL)/stm32f1xx_hal_adc.c \
$(HAL)/stm32f1xx_hal_adc_ex.c \
$(HAL)/stm32f1xx_hal.c \
$(HAL)/stm32f1xx_hal_rcc.c \
$(HAL)/stm32f1xx_hal_rcc_ex.c \
$(HAL)/stm32f1xx_hal_gpio.c \
$(HAL)/stm32f1xx_hal_dma.c \
$(HAL)/stm32f1xx_hal_cortex.c \
$(HAL)/stm32f1xx_hal_pwr.c \
$(HAL)/stm32f1xx_hal_flash.c \
$(HAL)/stm32f1xx_hal_flash_ex.c \
$(HAL)/stm32f1xx_hal_exti.c \
$(HAL)/stm32f1xx_hal_i2c.c \
$(HAL)/stm32f1xx_hal_spi.c \
$(HAL)/stm32f1xx_hal_uart.c \
Core/Src/system_stm32f1xx.c \
Core/Src/sysmem.c \
Core/Src/syscalls.c

# власний код проєкту збирається з -Wextra (вендорський HAL — без)
OWN_OBJS = $(addprefix $(BUILD_DIR)/,main.o bus_i2c_hal.o bus.o capture.o sensor.o controller.o logger.o console.o hog.o app_main.o bsp.o perfstat.o detect.o mpu6050.o bmp180.o incident.o)

# ASM sources
ASM_SOURCES =  \
startup_stm32f103xb.s

#######################################
# binaries
#######################################
PREFIX = arm-none-eabi-
# The gcc compiler bin path can be set with GCC_PATH (make GCC_PATH=/opt/gcc/bin)
# or the compiler can simply be in PATH.
ifdef GCC_PATH
CC = $(GCC_PATH)/$(PREFIX)gcc
AS = $(GCC_PATH)/$(PREFIX)gcc -x assembler-with-cpp
CP = $(GCC_PATH)/$(PREFIX)objcopy
SZ = $(GCC_PATH)/$(PREFIX)size
else
CC = $(PREFIX)gcc
AS = $(PREFIX)gcc -x assembler-with-cpp
CP = $(PREFIX)objcopy
SZ = $(PREFIX)size
endif
HEX = $(CP) -O ihex
BIN = $(CP) -O binary -S

#######################################
# CFLAGS
#######################################
# cpu: Cortex-M3, no FPU
CPU = -mcpu=cortex-m3
MCU = $(CPU) -mthumb

# macros for gcc
AS_DEFS =

C_DEFS =  \
-DUSE_HAL_DRIVER \
-DSTM32F103xB

AS_INCLUDES =

C_INCLUDES =  \
-ICore/Inc \
-IPlatform \
-IDevices \
-IApp \
-IMiddlewares/qpc/include \
-IMiddlewares/qpc/ports \
-IMiddlewares/FreeRTOS/include \
-IMiddlewares/FreeRTOS/portable/GCC/ARM_CM3 \
-IDrivers/STM32F1xx_HAL_Driver/Inc \
-IDrivers/STM32F1xx_HAL_Driver/Inc/Legacy \
-IDrivers/CMSIS/Device/ST/STM32F1xx/Include \
-IDrivers/CMSIS/Include

# compile gcc flags
ASFLAGS = $(MCU) $(AS_DEFS) $(AS_INCLUDES) $(OPT) -Wall -fdata-sections -ffunction-sections
CFLAGS += $(MCU) $(C_DEFS) $(C_INCLUDES) $(OPT) -Wall -fdata-sections -ffunction-sections

ifeq ($(DEBUG), 1)
CFLAGS += -g -gdwarf-2
FW_GIT := $(shell git rev-parse --short HEAD 2>/dev/null || echo unknown)
RTOS_TICK_HZ ?= 1000
CFLAGS += -fstack-usage -DFW_GIT=\"$(FW_GIT)\" -DRTOS_TICK_HZ=$(RTOS_TICK_HZ)
CFLAGS += $(if $(SCN_FATAL),-DSCN_FATAL=$(SCN_FATAL))
endif

# Generate dependency information
CFLAGS += -MMD -MP -MF"$(@:%.o=%.d)"

#######################################
# LDFLAGS
#######################################
LDSCRIPT = STM32F103C8Tx_FLASH.ld

# libraries
LIBS = -lc -lm -lnosys
LIBDIR =
LDFLAGS = $(MCU) -specs=nano.specs -T$(LDSCRIPT) $(LIBDIR) $(LIBS) -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref -Wl,--gc-sections -Wl,--print-memory-usage

# default action: build all
all: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin

#######################################
# build the application
#######################################
# list of objects
OBJECTS = $(addprefix $(BUILD_DIR)/,$(notdir $(C_SOURCES:.c=.o)))
vpath %.c $(sort $(dir $(C_SOURCES)))
# list of ASM program objects
OBJECTS += $(addprefix $(BUILD_DIR)/,$(notdir $(ASM_SOURCES:.s=.o)))
vpath %.s $(sort $(dir $(ASM_SOURCES)))

$(BUILD_DIR)/port.o: CFLAGS += -DRTOS_PORT_NO_ASSERT -DRTOS_START_WITHOUT_SVC
$(OWN_OBJS): CFLAGS += -Wextra

$(BUILD_DIR)/%.o: %.c Makefile | $(BUILD_DIR)
	$(CC) -c $(CFLAGS) -Wa,-a,-ad,-alms=$(BUILD_DIR)/$(notdir $(<:.c=.lst)) $< -o $@

$(BUILD_DIR)/%.o: %.s Makefile | $(BUILD_DIR)
	$(AS) -c $(CFLAGS) $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS) Makefile
	$(CC) $(OBJECTS) $(LDFLAGS) -o $@
	$(SZ) $@

$(BUILD_DIR)/%.hex: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(HEX) $< $@

$(BUILD_DIR)/%.bin: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(BIN) $< $@

$(BUILD_DIR):
	mkdir $@

#######################################
# clean up
#######################################
clean:
	-rm -fR $(BUILD_DIR)

#######################################
# dependencies
#######################################
-include $(wildcard $(BUILD_DIR)/*.d)

.PHONY: all clean
