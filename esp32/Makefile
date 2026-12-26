# autoMD firmware commands. Run "make" on its own to list them.
# Works from any terminal: ESP-IDF is activated automatically.

# ---- Settings ---------------------------------------------------------------
# Override one for a single run, for example:  make run PORT=COM7
PORT        ?= COM5
BAUD        ?= 460800
IDF_VERSION ?= v6.1.1
IDF_TOOLS   ?= C:/Espressif/tools
IDF_SOURCE  ?= C:/esp/$(IDF_VERSION)/esp-idf
UT_CC       ?= gcc
PYTHON      ?= python
PROJECT     := src
CLIP        ?= ../data/wav/93_pause_120_ag.wav

# The simulator needs more libraries than the rest, so prefer the repo's own Python
SIM_PYTHON  ?= $(firstword $(wildcard ../.venv/Scripts/python.exe) $(PYTHON))

# Every folder in integration_tests/ that is an ESP-IDF project
TESTS := $(patsubst %/CMakeLists.txt,%,$(wildcard integration_tests/*/CMakeLists.txt))

# Every unit test, by file name: ut_tracker_nco, ...
UT_FILES   := $(wildcard src/components/*/unit_tests/ut_*.c)
UNIT_TESTS := $(notdir $(basename $(UT_FILES)))
UT_DIRS    := $(sort $(patsubst %/,%,$(dir $(UT_FILES))))

# Every folder in model_tests/ that has a compare.py
MODEL_TESTS := $(patsubst %/compare.py,%,$(wildcard model_tests/*/compare.py))

# ---- Environment passed to idf.py -------------------------------------------
export ESPPORT    := $(PORT)
export ESPBAUD    := $(BAUD)
export PYTHONUTF8 := 1
export UT_CC

# ---- Internals --------------------------------------------------------------
SHELL       := powershell.exe
.SHELLFLAGS := -NoProfile -ExecutionPolicy Bypass -Command

# idf.py refuses to run if it sees Git Bash's MSYSTEM variable, so clear it.
ACTIVATE := $$env:MSYSTEM = $$null; . '$(IDF_TOOLS)/Microsoft.$(IDF_VERSION).PowerShell_profile.ps1' *> $$null
IDF       = @$(ACTIVATE); idf.py -C $(PROJECT) $(1); exit $$LASTEXITCODE
PARTTOOL  = '$(IDF_SOURCE)/components/partition_table/parttool.py' --port $(PORT) --baud $(BAUD)

# Unit tests run on this computer. Each is built with Unity (it comes with
# ESP-IDF) and every .c file of the component it belongs to. dsp_math has only a
# header, so any component can use it. A test missing its RUN_TEST line is an
# unused function, which stops the build.
UNITY    := $(IDF_SOURCE)/components/unity/unity/src
UT_FILE   = $(filter %/$@.c,$(UT_FILES))
UT_COMP   = $(patsubst %/unit_tests/$@.c,%,$(UT_FILE))
UT_EXE    = build/unit_tests/$@.exe
UT_BUILD  = $(UT_CC) -Wall -Wextra -Werror=unused-function -I$(UT_COMP) -I$(UT_COMP)/include \
            -Isrc/components/dsp_math/include -I$(UNITY) \
            $(UT_FILE) $(wildcard $(UT_COMP)/*.c) $(UNITY)/unity.c -lm -o $(UT_EXE)
UT_NO_CC := No C compiler ($(UT_CC)). Install one, then reopen the terminal: \
            winget install --id BrechtSanders.WinLibs.POSIX.UCRT --exact

define NEWLINE


endef

define HELP
make build       Compile
make flash       Compile and copy to the board
make monitor     Show what the board prints (Ctrl+] to exit)
make run         flash + monitor
make clip        Copy a recording to the board, to play instead of live input
                 (CLIP=$(CLIP))
make size        Show flash and RAM use
make menuconfig  Browse the ESP-IDF settings
make reconfig    Apply changes made to sdkconfig.defaults
make clean       Delete all build output
make ports       List serial ports

make pedal_sim   Try the pedal's controls in a window, on this computer
make pedal_sim_test  Check the logic behind those controls

Unit tests (on this computer):
  make unit_tests$(foreach t,$(UT_DIRS) $(UNIT_TESTS),$(NEWLINE)  make $(t))

Model tests (C against the notebook, on this computer):
  make model_tests$(foreach t,$(MODEL_TESTS),$(NEWLINE)  make $(t))

Integration tests (flash + monitor, replaces the firmware on the board):$(foreach t,$(TESTS),$(NEWLINE)  make $(t))

PORT=$(PORT)  BAUD=$(BAUD)  ESP-IDF=$(IDF_VERSION)
endef

# ---- Commands ---------------------------------------------------------------
.DEFAULT_GOAL := help
.PHONY: help build flash monitor run clip size menuconfig reconfig clean ports $(TESTS) $(TESTS:%=%/) \
        unit_tests $(UNIT_TESTS) $(UT_DIRS) $(UT_DIRS:%=%/) \
        $(UT_FILES) model_tests $(MODEL_TESTS) $(MODEL_TESTS:%=%/) \
        pedal_sim pedal_sim/ pedal_sim_test FORCE

help:
	@$(info $(HELP))exit 0

build:
	$(call IDF,build)

flash:
	$(call IDF,flash)

monitor:
	$(call IDF,monitor)

run:
	$(call IDF,flash monitor)

# Convert a recording and write it to the clip partition. It stays there when the firmware
# changes, so this is only needed once per recording, after a first "make flash".
clip:
	@$(PYTHON) tools/make_clip.py '$(CLIP)' build/clip.bin; exit $$LASTEXITCODE
	@$(ACTIVATE); python $(PARTTOOL) write_partition --partition-name=clip --input=build/clip.bin; exit $$LASTEXITCODE

# Run any integration test by its folder; a trailing slash is fine too.
$(TESTS) $(TESTS:%=%/): PROJECT = $(@:/=)
$(TESTS) $(TESTS:%=%/):
	$(call IDF,flash monitor)

# Carries on after a failed test file, and still fails at the end.
unit_tests:
	@& '$(MAKE)' --no-print-directory -k $(UNIT_TESTS); exit $$LASTEXITCODE

# Run one component's unit tests by folder; a trailing slash is fine too.
$(UT_DIRS) $(UT_DIRS:%=%/):
	@& '$(MAKE)' --no-print-directory -k $(notdir $(basename $(filter $(@:/=)/%,$(UT_FILES)))); exit $$LASTEXITCODE

# Run one unit test by its file.
$(UT_FILES):
	@& '$(MAKE)' --no-print-directory $(notdir $(basename $@)); exit $$LASTEXITCODE

$(UNIT_TESTS):
	@if (-not (Get-Command $(UT_CC) -ErrorAction Ignore)) { '$(UT_NO_CC)'; exit 1 }
	@New-Item -ItemType Directory -Force build/unit_tests | Out-Null
	@$(UT_BUILD); if (-not $$?) { exit 1 }; & ./$(UT_EXE); exit $$LASTEXITCODE

# Compare the C with the notebook. Carries on after a failed test, like unit_tests.
model_tests:
	@& '$(MAKE)' --no-print-directory -k $(MODEL_TESTS); exit $$LASTEXITCODE

# Run one model test by its folder; a trailing slash is fine too.
$(MODEL_TESTS) $(MODEL_TESTS:%=%/):
	@& '$(PYTHON)' $(@:/=)/compare.py; exit $$LASTEXITCODE

# The pedal as a window, running the same C as the board.
pedal_sim pedal_sim/:
	@& '$(SIM_PYTHON)' pedal_sim/gui.py; exit $$LASTEXITCODE

pedal_sim_test:
	@& '$(SIM_PYTHON)' pedal_sim/test_controls.py; exit $$LASTEXITCODE

size:
	$(call IDF,size)

menuconfig:
	$(call IDF,menuconfig)

# sdkconfig.defaults is ignored while an sdkconfig exists, so remove that first.
# This also discards anything changed in menuconfig.
reconfig:
	@Remove-Item -ErrorAction Ignore $(PROJECT)/sdkconfig; exit 0
	$(call IDF,reconfigure)

clean:
	$(call IDF,fullclean)

ports:
	@Get-CimInstance Win32_PnPEntity -Filter "Name LIKE '%(COM%'" | ForEach-Object Name

# Paths copied from VS Code start at the repo root, so drop the leading esp32/.
esp32/%: FORCE
	@& '$(MAKE)' --no-print-directory $*; exit $$LASTEXITCODE

FORCE:
