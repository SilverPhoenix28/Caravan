# Shortcuts for Caravan's everyday commands (GNU make, macOS / Linux / WSL).
#
#   make            list the targets
#   make wizard     choose the capabilities and build the client
#   make wizard-gui the same in a browser page (edit settings files, backups)
#
# Each target is a thin wrapper over a command documented in docs/README.md;
# `make -n <target>` prints it without running it. Windows (MSVC) has no make
# by default: use the cmake / python commands from docs/README.md there.
#
# Settings, on the command line (make run DATA=~/RO) or in the environment:
#   PRESET       CMake preset (default: macos-clang on macOS, linux-gcc on Linux)
#   DATA         RO data folder (a copy) for run / smoke / install
#   SELECTION    capability selection JSON (wizard --save / --load)
#   ACCOUNT PASSWORD   login for run / run-caravan / smoke / validate (required)
#   SERVER SEX SERVER_NAME   server for the plain build (127.0.0.1), M, "<server name>" (Local)
#   FRAMES       frames for smoke (default 600)
#   WIZARD_ARGS  more caravan_wizard.py flags, e.g. WIZARD_ARGS="--tests"
#   ARGS         more caravan arguments for run / run-caravan / smoke

.DEFAULT_GOAL := help
SHELL := /bin/bash

UNAME := $(shell uname -s)
ifeq ($(UNAME),Darwin)
  # This Mac's architecture: macos-clang (Apple Silicon) or macos-clang-x64 (Intel).
  PRESET ?= $(if $(filter x86_64,$(shell uname -m)),macos-clang-x64,macos-clang)
else
  PRESET ?= linux-gcc
endif

PY          ?= python3
CMAKE       ?= cmake
CTEST       ?= ctest
BUILD_DIR   ?= build/port/$(PRESET)
CARAVAN_DIR ?= build/port/caravan-$(PRESET)
WIZARD      := $(PY) Port/tools/caravan_wizard.py
WIZARD_GUI  := $(PY) Port/tools/caravan_wizard_gui.py

DATA        ?=
SELECTION   ?=
SERVER      ?= 127.0.0.1
ACCOUNT     ?=
PASSWORD    ?=
SEX         ?= M
SERVER_NAME ?= Local
FRAMES      ?= 600
WIZARD_ARGS ?=
ARGS        ?=

BASELINE    ?= build/exe-baseline
APPIMAGE_DIR ?= $(BUILD_DIR)

# zsh passes DATA=~/RO to make unexpanded, and a quoted "~" never expands.
home         = $(patsubst ~%,$(HOME)%,$(1))
DATA_DIR     = $(call home,$(DATA))
SELECTION_FILE = $(call home,$(SELECTION))

# --data for the wizard (macOS: copies caravan.app there) and the client.
data_flag    = $(if $(DATA),--data "$(DATA_DIR)")
login        = -t:$(PASSWORD) $(ACCOUNT) $(SEX) "$(SERVER_NAME)"
login_hint   = -t:$(or $(PASSWORD),<password>) $(or $(ACCOUNT),<account>) $(SEX) "$(SERVER_NAME)"

define need_data
	@if [ -z "$(DATA)" ]; then echo "Set DATA to (a copy of) your RO folder: make $@ DATA=~/RO" >&2; exit 2; fi
endef

define need_login
	@if [ -z "$(ACCOUNT)" ] || [ -z "$(PASSWORD)" ]; then \
	  echo "Set the login: make $@ DATA=... ACCOUNT=<account> PASSWORD=<password>" >&2; exit 2; fi
endef

define need_selection
	@if [ -z "$(SELECTION)" ]; then echo "Set SELECTION to a selection JSON: make $@ SELECTION=my-server.json" >&2; exit 2; fi
endef

.PHONY: help
help: ## list the targets
	@echo "Caravan: make <target> [PRESET=$(PRESET)] [DATA=<RO folder>] [SELECTION=<file.json>]"
	@awk 'BEGIN {FS = ":.*## "} /^## / {printf "\n\033[1m%s\033[0m\n", substr($$0, 4)} \
	     /^[a-zA-Z0-9_.-]+:.*## / {printf "  \033[36m%-20s\033[0m %s\n", $$1, $$2}' $(MAKEFILE_LIST)
	@echo
	@echo "Settings and what each target runs: the top of this Makefile; make -n <target>."

## Build wizard (capabilities, build/port/caravan-<preset>)

.PHONY: wizard wizard-gui wizard-recommended wizard-load wizard-save wizard-list
wizard: ## choose the capabilities interactively, then build (starts from SELECTION when set)
	$(WIZARD) $(if $(PRESET),--preset $(PRESET)) $(if $(SELECTION),--load "$(SELECTION_FILE)") $(data_flag) $(WIZARD_ARGS)

wizard-gui: ## the wizard in a browser page: edit settings files, restore / save backups (starts from SELECTION when set)
	$(WIZARD_GUI) $(if $(SELECTION),--load "$(SELECTION_FILE)")

wizard-recommended: ## build the recommended capabilities, no questions
	$(WIZARD) --yes --preset $(PRESET) --recommended $(data_flag) $(WIZARD_ARGS)

wizard-load: ## build the selection in SELECTION, no questions
	$(need_selection)
	$(WIZARD) --yes --preset $(PRESET) --load "$(SELECTION_FILE)" $(data_flag) $(WIZARD_ARGS)

wizard-save: ## choose interactively and save to SELECTION, without building
	$(need_selection)
	$(WIZARD) --preset $(PRESET) --dry-run --save "$(SELECTION_FILE)" $(if $(wildcard $(SELECTION_FILE)),--load "$(SELECTION_FILE)") $(WIZARD_ARGS)

wizard-list: ## list the capabilities
	$(WIZARD) --list

## Plain build (no capabilities, build/port/<preset>)

.PHONY: configure build test app appimage all clean
configure: ## configure the plain build
	$(CMAKE) --preset $(PRESET)

build: configure ## build the client and the tools
	$(CMAKE) --build --preset $(PRESET)

test: build ## build, then run the tests
	$(CTEST) --preset $(PRESET)

app: configure ## macOS: pack bin/caravan.app
	$(CMAKE) --build --preset $(PRESET) --target caravan_app

appimage: configure ## Linux: pack bin/caravan into an AppImage (APPIMAGE_DIR: which build, default the plain one)
	$(CMAKE) --build "$(APPIMAGE_DIR)" --target caravan
	Port/tools/linux/make_appimage.sh "$(APPIMAGE_DIR)/bin"

all: test ## build and test (and pack caravan.app on macOS)
ifeq ($(UNAME),Darwin)
	$(CMAKE) --build --preset $(PRESET) --target caravan_app
endif

clean: ## delete the plain build tree (keeps the Caravan, sanitizer and exe trees)
	rm -rf "$(BUILD_DIR)"

## Run (DATA=<a copy of your RO folder>)

.PHONY: run run-caravan smoke validate install
run: ## run the plain build against SERVER (default 127.0.0.1)
	$(need_data)
	$(need_login)
	"$(BUILD_DIR)/bin/caravan" --data "$(DATA_DIR)" --server $(SERVER) $(login) $(ARGS)

run-caravan: ## run the wizard's build (its server comes from clientinfo.xml when built in)
	$(need_data)
	$(need_login)
	"$(CARAVAN_DIR)/bin/caravan" --data "$(DATA_DIR)" $(login) $(ARGS)

smoke: ## run the plain build for FRAMES frames, no sound, message boxes logged
	$(need_data)
	$(need_login)
	RODECOMP_AUDIO=null RODECOMP_NO_DIALOGS=1 "$(BUILD_DIR)/bin/caravan" --data "$(DATA_DIR)" --server $(SERVER) \
	  --frames $(FRAMES) $(login) $(ARGS)

validate: ## run the plain build with the Vulkan validation layers
	$(need_data)
	$(need_login)
	"$(BUILD_DIR)/bin/caravan" --data "$(DATA_DIR)" --server $(SERVER) --validation $(login) $(ARGS)

install: ## macOS: copy the wizard's caravan.app into DATA
	$(need_data)
	@test -d "$(CARAVAN_DIR)/bin/caravan.app" || { echo "No $(CARAVAN_DIR)/bin/caravan.app: run make wizard first" >&2; exit 1; }
	rm -rf "$(DATA_DIR)/caravan.app" && cp -R "$(CARAVAN_DIR)/bin/caravan.app" "$(DATA_DIR)/caravan.app"
	@echo 'Run it with: open -n "$(DATA_DIR)/caravan.app" --args $(login_hint)'

## Debugging builds (trees of their own)

.PHONY: tsan audit
tsan: ## ThreadSanitizer build in build/port/<preset>-tsan
	$(CMAKE) --preset $(PRESET) -B "build/port/$(PRESET)-tsan" -DRODECOMP_PORT_TSAN=ON
	$(CMAKE) --build "build/port/$(PRESET)-tsan" --target caravan

audit: ## list 64-to-32-bit narrowing (RODECOMP_PORT_X64_AUDIT) in build/port/<preset>-audit
	$(CMAKE) --preset $(PRESET) -B "build/port/$(PRESET)-audit" -DRODECOMP_PORT_X64_AUDIT=ON
	$(CMAKE) --build "build/port/$(PRESET)-audit" --target caravan

## Matching build (x86 Ragexe.exe; needs the td toolchain, AGENTS.md)

.PHONY: exe exe-baseline exe-compare
exe: ## build the matching Ragexe.exe into build/exe
	$(PY) scripts/exe/build_exe.py

exe-baseline: ## on a clean tree: build it and keep it as BASELINE (build/exe-baseline)
	$(PY) scripts/exe/build_exe.py
	mkdir -p "$(BASELINE)" && cp build/exe/Ragexe.exe "$(BASELINE)/Ragexe.exe"

exe-compare: ## after Source/ edits: clean rebuild, compare with BASELINE (must say MATCHING BUILD UNCHANGED)
	@test -f "$(BASELINE)/Ragexe.exe" || { echo "No $(BASELINE)/Ragexe.exe: run make exe-baseline on a clean tree first" >&2; exit 1; }
	rm -rf build/exe
	RODECOMP_OBJECT_CACHE=off $(PY) scripts/exe/build_exe.py
	$(PY) Port/tools/compare_exe.py build/exe/Ragexe.exe "$(BASELINE)/Ragexe.exe"
