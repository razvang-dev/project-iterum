CXX ?= g++
CC ?= cc
CXXFLAGS ?= -std=c++17 -O3 -Wall -Wextra -Werror
CFLAGS ?= -std=c99 -O3 -Wall -Wextra -Werror
# Detect optional native SHA-1 acceleration. Set MMC_OPENSSL=0 for portable builds.
MMC_OPENSSL ?= $(shell pkg-config --exists libcrypto 2>/dev/null && echo 1 || echo 0)
ifeq ($(MMC_OPENSSL),1)
MMC_FLAGS = -DITERUM_MMC_OPENSSL $(shell pkg-config --cflags libcrypto 2>/dev/null)
MMC_LIBS = -lcrypto
endif
CORE = src/firmware.cpp src/integrity.cpp src/decode.cpp src/cpu.cpp src/timing.cpp src/board_bus.cpp src/display.cpp src/mdi.cpp src/provision.cpp src/bluetooth.cpp src/flash_state.cpp src/sim.cpp src/audio_dsp.cpp src/radio_dsp.cpp src/radio_path.cpp src/audio.cpp src/keypad.cpp src/memory_card.cpp src/ecp_identity.cpp src/mmc_identity.cpp src/mmc_recovery.cpp src/cell.cpp src/snapshot.cpp
HEADERS = src/imei.hpp src/integrity.hpp src/known_firmware.hpp src/transform_data.hpp src/mmc_identity.hpp src/firmware.hpp src/cpu.hpp src/timing.hpp src/display.hpp src/network.hpp src/mdi.hpp src/bluetooth.hpp src/sim.hpp src/audio_dsp.hpp src/audio.hpp src/audio_mix.hpp src/synth.h src/audio_ints.h src/dsp_cpu.h src/dsp_cpu_ops.h src/dsp_chip.h src/dsp_chip_regs.h src/audio_dsp_core.h src/dsp_cpu_int.h src/radio_dsp_core.h src/gsm_burst.h src/radio_dsp.hpp src/radio_path.hpp src/dsp_log.h src/keypad.hpp src/memory_card.hpp src/ecp_identity.hpp src/cell.hpp src/snapshot.hpp
FILTER_DIR = src/display_filters
FILTER_OBJ = build/DisplayFilters.o
SYNTH_OBJ = build/synth.o
# Ported DSP core (C99): C55x CPU and its idle loops, C5509 peripherals, the
# audio DSP, the cellular DSP and its GSM bursts, logging.
DSP_OBJ = build/dsp_cpu.o build/dsp_cpu_idle.o build/dsp_chip.o build/audio_dsp_core.o build/radio_dsp_core.o build/gsm_burst.o build/dsp_log.o
DSP_HEADERS = src/dsp_cpu.h src/dsp_cpu_int.h src/dsp_cpu_ops.h src/dsp_chip.h src/dsp_chip_regs.h src/audio_dsp_core.h src/radio_dsp_core.h src/gsm_burst.h src/synth.h src/dsp_log.h src/audio_ints.h
COMPANION_C = $(wildcard src/companion/*.c)
COMPANION_OBJ = $(patsubst src/companion/%.c,build/companion_%.o,$(COMPANION_C))
COMPANION_HEADERS = $(wildcard src/companion/*.h)
CORE_OBJ = $(FILTER_OBJ) $(SYNTH_OBJ) $(DSP_OBJ) $(COMPANION_OBJ)
HEADERS += src/storage_bridge.hpp src/cache_data.hpp src/power.hpp src/fbus.hpp $(COMPANION_HEADERS)
$(COMPANION_OBJ): build/companion_%.o: src/companion/%.c $(COMPANION_HEADERS)
	mkdir -p build
	$(CC) $(CFLAGS) -D_GNU_SOURCE -c $< -o $@

.DEFAULT_GOAL := all
all: build/iterum
$(FILTER_OBJ): $(FILTER_DIR)/DisplayFilters.c $(FILTER_DIR)/DisplayFilters.h
	mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@
$(SYNTH_OBJ): src/synth.c src/synth.h src/audio_ints.h
	mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@
$(DSP_OBJ): build/%.o: src/%.c $(DSP_HEADERS)
	mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@
build/iterum: src/main.cpp $(CORE) $(HEADERS) $(CORE_OBJ)
	mkdir -p build
	$(CXX) $(CXXFLAGS) $(MMC_FLAGS) -flto src/main.cpp $(CORE) $(CORE_OBJ) -lm -pthread $(MMC_LIBS) -o $@
clean:
	rm -rf build build-win
build/cpu_test: tests/cpu_test.cpp $(CORE) $(HEADERS) $(CORE_OBJ)
	mkdir -p build
	$(CXX) $(CXXFLAGS) $(MMC_FLAGS) tests/cpu_test.cpp $(CORE) $(CORE_OBJ) -lm -pthread $(MMC_LIBS) -o $@
test: build/cpu_test build/ecp_test build/dsp_test build/companion_test
	./build/cpu_test
	./build/ecp_test
	./build/dsp_test
	./build/companion_test
	python3 tests/card_tools_test.py
	python3 tests/storage_client_test.py
	python3 tests/mmc_browse_test.py
	python3 tests/qd_swap_test.py
	python3 tests/game_mode_test.py
	python3 tests/debug_log_test.py
	python3 tests/input_sound_test.py
DSP_TESTS = tests/dsp_test.c tests/dsp_cpu_test.c tests/dsp_chip_test.c tests/radio_dsp_test.c
build/dsp_test: $(DSP_TESTS) tests/dsp_test.h $(DSP_OBJ) $(SYNTH_OBJ)
	mkdir -p build
	$(CC) $(CFLAGS) $(DSP_TESTS) $(DSP_OBJ) $(SYNTH_OBJ) -lm -o $@
build/ecp_test: tests/ecp_test.cpp src/ecp_identity.cpp src/ecp_identity.hpp src/mmc_identity.cpp src/mmc_recovery.cpp src/mmc_identity.hpp src/memory_card.cpp src/memory_card.hpp src/firmware.cpp src/integrity.cpp src/decode.cpp src/integrity.hpp src/firmware.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) $(MMC_FLAGS) tests/ecp_test.cpp src/ecp_identity.cpp src/mmc_identity.cpp src/mmc_recovery.cpp src/memory_card.cpp src/firmware.cpp src/integrity.cpp src/decode.cpp -pthread $(MMC_LIBS) -o $@
# Windows x86-64 console build, cross-compiled with MinGW-w64.
WIN = x86_64-w64-mingw32
WIN_C = $(patsubst build/%.o,src/%.c,$(SYNTH_OBJ) $(DSP_OBJ)) $(FILTER_DIR)/DisplayFilters.c $(COMPANION_C)
windows: build-win/iterum.exe
build-win/iterum.exe: src/main.cpp $(CORE) $(HEADERS) $(DSP_HEADERS) $(WIN_C) src/windows/iterum.rc src/windows/iterum.manifest
	mkdir -p build-win
	for f in $(WIN_C); do $(WIN)-gcc-posix $(CFLAGS) -D__USE_MINGW_ANSI_STDIO=1 -c $$f -o build-win/$$(echo $$f | sed 's|/|_|g; s|\.c$$|.o|') || exit 1; done
	cd src/windows && $(WIN)-windres iterum.rc -O coff -o ../../build-win/iterum_rc.o
	$(WIN)-g++-posix $(CXXFLAGS) -flto src/main.cpp $(CORE) build-win/*.o -static -lm -pthread -o $@
.PHONY: all test clean windows

build/companion_test: tests/companion/runner.c tests/companion/test_battery.c tests/companion/test_gprs.c tests/companion/test_jit.c $(COMPANION_OBJ)
	mkdir -p build
	$(CC) $(CFLAGS) -Isrc/companion tests/companion/runner.c tests/companion/test_battery.c tests/companion/test_gprs.c tests/companion/test_jit.c $(COMPANION_OBJ) -lm -pthread -o $@
