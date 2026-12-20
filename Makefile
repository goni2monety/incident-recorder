# Root Makefile: thin wrapper around the Docker toolchain image and Wokwi.
#
#   docker build -t stm32-build docker/   # once
#   make build        # compile firmware/ inside the container
#   make flash        # build + (re)start the simulation = "flash" for Wokwi
#   make monitor      # UART monitor of the simulated board
#   make sim-test     # run the automation scenario (needs WOKWI_CLI_TOKEN)
#
# Run it from Linux, macOS, WSL or Git Bash (needs `id`).

IMAGE       ?= stm32-build
DOCKER_USER ?= $(shell id -u):$(shell id -g)
ELF         ?= firmware/build/firmware.elf
SERIAL_LOG  ?= firmware/build/serial.log

.PHONY: all drivers build local clean size flash monitor sim sim-test

all: build

# драйвери HAL/CMSIS завантажуються за зафіксованими комітами (див. scripts/fetch-drivers.sh)
drivers:
	bash scripts/fetch-drivers.sh

# --user is important: otherwise build artifacts belong to root on the host
build: drivers
	docker run --rm -v "$(CURDIR)":/workspace -w /workspace \
		--user $(DOCKER_USER) $(IMAGE) \
		make -C firmware all

# same build without Docker (arm-none-eabi-gcc must be in PATH)
local: drivers
	$(MAKE) -C firmware all

clean:
	docker run --rm -v "$(CURDIR)":/workspace -w /workspace \
		--user $(DOCKER_USER) $(IMAGE) \
		make -C firmware clean

size:
	arm-none-eabi-size $(ELF)

# Wokwi has no programmer: "flashing" = restart the simulator with the new ELF
flash: build
	@echo "Build done. In VS Code press F1 -> 'Wokwi: Start Simulator'."
	@echo "Or run 'make sim' if wokwi-cli and WOKWI_CLI_TOKEN are set up."

sim: build
	wokwi-cli --serial-log-file $(SERIAL_LOG) .

# UART monitor: the simulated board's USART1 (PA9/PA10); input goes to the board
monitor:
	wokwi-cli --interactive .

sim-test: build
	wokwi-cli --scenario test/lab1.test.yaml --timeout 20000 \
		--serial-log-file $(SERIAL_LOG) .
