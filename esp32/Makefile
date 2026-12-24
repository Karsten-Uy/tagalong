# autoMD firmware commands. Run "make" on its own to list them.
# Works from any terminal: ESP-IDF is activated automatically.

# ---- Settings ---------------------------------------------------------------
# Override one for a single run, for example:  make run PORT=COM7
PORT        ?= COM5
BAUD        ?= 460800
IDF_VERSION ?= v6.1.1
IDF_TOOLS   ?= C:/Espressif/tools
PROJECT     := src

# ---- Environment passed to idf.py -------------------------------------------
export ESPPORT    := $(PORT)
export ESPBAUD    := $(BAUD)
export PYTHONUTF8 := 1

# ---- Internals --------------------------------------------------------------
SHELL       := powershell.exe
.SHELLFLAGS := -NoProfile -ExecutionPolicy Bypass -Command

# idf.py refuses to run if it sees Git Bash's MSYSTEM variable, so clear it.
ACTIVATE := $$env:MSYSTEM = $$null; . '$(IDF_TOOLS)/Microsoft.$(IDF_VERSION).PowerShell_profile.ps1' *> $$null
IDF       = @$(ACTIVATE); idf.py -C $(PROJECT) $(1); exit $$LASTEXITCODE

define HELP
make build       Compile
make flash       Compile and copy to the board
make monitor     Show what the board prints (Ctrl+] to exit)
make run         flash + monitor
make size        Show flash and RAM use
make menuconfig  Browse the ESP-IDF settings
make reconfig    Apply changes made to sdkconfig.defaults
make clean       Delete all build output
make ports       List serial ports

PORT=$(PORT)  BAUD=$(BAUD)  ESP-IDF=$(IDF_VERSION)
endef

# ---- Commands ---------------------------------------------------------------
.DEFAULT_GOAL := help
.PHONY: help build flash monitor run size menuconfig reconfig clean ports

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
