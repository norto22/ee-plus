# EE+ for Empire Earth: build and checks. BUILDING.md explains each step.
#
#   make               the renderer (EEPlusDisplay.dll) and the launcher, into build/
#   make package DATA=<folder>   the package, with the interface data made from your own game
#   make setup         EE Plus Setup.exe from that package
#   make check         every check but the one that needs the game (make game-smoke)
#
# On a PC without the tools, tools/ci/pierre.sh runs any of these in the build image, for example:
#   tools/ci/pierre.sh package setup DATA=out/data

CC       = i686-w64-mingw32-gcc
WINDRES  = i686-w64-mingw32-windres
MAKENSIS = makensis
PYTHON   = python3
BUILD    = build
# the folder of product.h; tools/ci/verify_identical.py points it at tests/legacy to put the old names back
NAMES_IN = src

export PYTHONDONTWRITEBYTECODE = 1
export PYTHONUNBUFFERED = 1
export EEP_PRODUCT_H = $(NAMES_IN)/product.h
# (make 4.3 does not hand exported variables to $(shell), so it is given here too)
name = $(shell EEP_PRODUCT_H=$(NAMES_IN)/product.h $(PYTHON) src/product.py get $(1))
GEN  = $(BUILD)/gen
INC  = -I$(GEN) -I$(NAMES_IN) -Isrc
WARN = -Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type

# the order is the order of the code in the DLL: keep it
RENDERER_C = $(addprefix src/renderer/, eeplus_renderer.c dd_main.c d3d_device.c text.c shadow.c msaa.c post.c panel.c \
	matchinfo.c net.c lang.c graphs.c diag.c techtree.c discord.c gamemodes.c computer.c)
LAUNCHER_C = src/launcher/launcher.c
HEADERS    = $(NAMES_IN)/product.h src/version.h
DLL        = $(BUILD)/$(call name,EEP_DLL)
# "EE Plus Launcher.exe" has spaces, which make cannot use in a target: build/launcher.done stands for it
LAUNCHER   = $(BUILD)/$(call name,EEP_LAUNCHER_EXE)
SETUP     ?= $(BUILD)/$(call name,EEP_FILE_NAME) Setup.exe

.PHONY: all package setup check clean tree-check paths-check names-check docs-check verify-identical \
	package-test setup-check test test-python test-c lint lint-baseline prove-checks game-smoke

all: $(DLL) $(BUILD)/launcher.done

$(GEN)/%: src/renderer/% src/product.py $(HEADERS)
	$(PYTHON) src/product.py stamp $< $@
$(GEN)/%: src/launcher/% src/product.py $(HEADERS)
	$(PYTHON) src/product.py stamp $< $@
$(GEN)/product.nsh: src/product.py $(HEADERS)
	mkdir -p $(GEN) && $(PYTHON) src/product.py nsh $@

$(DLL): $(RENDERER_C) $(wildcard src/renderer/*.h) $(GEN)/eeplus_renderer.def $(HEADERS) Makefile
	$(CC) -O2 $(WARN) -Wno-missing-field-initializers -std=gnu11 $(INC) -shared -o $@ $(RENDERER_C) $(GEN)/eeplus_renderer.def \
		-ld3d11 -ldxguid -lgdi32 -luser32 -lwinmm -lws2_32 -static-libgcc -s

$(GEN)/launcher.res: src/launcher/launcher.rc $(GEN)/launcher.manifest $(wildcard src/launcher/*.ttf) src/launcher/eeplus.ico src/launcher/bg.jpg $(HEADERS) Makefile
	$(WINDRES) $(INC) -Isrc/launcher $< -O coff -o $@

$(BUILD)/launcher.done: $(LAUNCHER_C) $(wildcard src/launcher/*.inc src/launcher/*.h) $(GEN)/launcher.res $(HEADERS) Makefile
	$(CC) -O2 $(WARN) -municode -std=gnu11 $(INC) -mwindows -o "$(LAUNCHER)" $(LAUNCHER_C) $(GEN)/launcher.res \
		-lgdi32 -luser32 -lole32 -loleaut32 -luuid -lshell32 -lwinhttp -static-libgcc -s
	touch $@

# the package Setup carries: the programs plus the interface data made from your own game (BUILDING.md)
package: all
	$(PYTHON) src/package.py --build $(BUILD) --out "$(BUILD)/pkg/$(call name,EEP_TOOLS_DIR)" --data "$(DATA)"

PKG ?= $(BUILD)/pkg/$(call name,EEP_TOOLS_DIR)
setup: $(GEN)/product.nsh
	$(MAKENSIS) -V2 "-DGEN=$(abspath $(GEN))" "-DPKG=$(abspath $(PKG))" "-DOUT=$(CURDIR)/$(SETUP)" src/setup/setup.nsi

clean:
	rm -rf $(BUILD)

# ---------------------------------------------------------------- checks
tree-check paths-check names-check docs-check:
	$(PYTHON) tools/ci/checks.py $@
verify-identical:
	$(PYTHON) tools/ci/verify_identical.py
package-test: all
	$(PYTHON) tools/ci/package_test.py
# Setup itself, from the made-up package: it refuses a folder with Re-Vision and changes nothing
setup-check: package-test
	$(MAKE) setup PKG="$(BUILD)/package-test/$(call name,EEP_TOOLS_DIR)" SETUP="$(BUILD)/package-test/EE Plus Test Setup.exe"
	$(PYTHON) tools/ci/setup_check.py
test: test-python test-c
test-python:
	EEP_DATS=tests/fixtures/dats $(PYTHON) -m pytest -q -p no:cacheprovider tests/python
test-c:
	$(PYTHON) tools/ci/run_c_tests.py $(filter-out %/net.c,$(RENDERER_C))
prove-checks:
	$(PYTHON) tools/ci/prove_checks.py
lint-baseline:
	$(PYTHON) tools/ci/lint.py --baseline
lint:
	$(PYTHON) tools/ci/lint.py
game-smoke: all verify-identical
	$(PYTHON) tools/ci/game_smoke.py

ifdef EEP_IN_IMAGE
check: tree-check paths-check names-check docs-check all setup-check verify-identical test lint prove-checks
else
check:
	tools/ci/pierre.sh check
endif
