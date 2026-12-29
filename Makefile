# EE+ for Empire Earth: build and checks. BUILDING.md explains each step.
#
#   make               the renderer (EEPlusDisplay.dll) and the launcher, into build/
#   make data          the interface data from your own game, into out/data (or DATA=<folder>)
#   make package DATA=<folder>   the package, with the interface data made from your own game
#   make setup         EE Plus Setup.exe from that package
#   make release       signs that Setup and hands it to GitHub: merging the pull request then publishes it
#   make check         every check but the one that needs the game (make game-smoke)
#
# On a PC without the tools, tools/ci/pierre.sh runs any of these in the build image, for example:
#   tools/ci/pierre.sh package setup DATA=out/data
# and tools/ci/data/run.sh makes the data there, from the copy of the game on that server.

CC       = i686-w64-mingw32-gcc
WINDRES  = i686-w64-mingw32-windres
MAKENSIS = makensis
PYTHON   = python3
BUILD    = build
# the folder of product.h
NAMES_IN = src

export PYTHONDONTWRITEBYTECODE = 1
export PYTHONUNBUFFERED = 1
export EEP_PRODUCT_H = $(NAMES_IN)/product.h
# (make 4.3 does not hand exported variables to $(shell), so it is given here too)
name = $(shell EEP_PRODUCT_H=$(NAMES_IN)/product.h $(PYTHON) src/product.py get $(1))
GEN  = $(BUILD)/gen
INC  = -I$(GEN) -I$(NAMES_IN) -Isrc
WARN = -Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type

RENDERER_C = $(addprefix src/renderer/, eeplus_renderer.c dd_main.c d3d_device.c trace.c hud.c popup.c minimap.c canvas.c text.c shadow.c msaa.c post.c panel.c \
	matchinfo.c net.c lang.c graphs.c diag.c techtree.c discord.c gamemodes.c computer.c vanilla.c)
LAUNCHER_C = src/launcher/launcher.c src/third_party/blast.c
HEADERS    = $(NAMES_IN)/product.h src/version.h src/look.h src/look_grain.h
DLL        = $(BUILD)/$(call name,EEP_DLL)
# "EE Plus Launcher.exe" has spaces, which make cannot use in a target: build/launcher.done stands for it
LAUNCHER   = $(BUILD)/$(call name,EEP_LAUNCHER_EXE)
SETUP     ?= $(BUILD)/$(call name,EEP_FILE_NAME) Setup.exe

.PHONY: all data package setup release check clean tree-check paths-check names-check look-check docs-check \
	package-test setup-check install-test test test-python test-c lint lint-baseline prove-checks game-smoke bench shader-check

all: $(DLL) $(BUILD)/launcher.done

$(GEN)/%: src/renderer/% src/product.py $(HEADERS)
	$(PYTHON) src/product.py stamp $< $@
$(GEN)/%: src/launcher/% src/product.py $(HEADERS)
	$(PYTHON) src/product.py stamp $< $@
$(GEN)/product.nsh: src/product.py $(HEADERS)
	mkdir -p $(GEN) && $(PYTHON) src/product.py nsh $@

# the shaders, compiled for every anti-aliasing level; one that does not compile stops the build
$(GEN)/shaders.h: $(wildcard src/renderer/shaders/*) tools/ci/shaders.py
	$(PYTHON) tools/ci/shaders.py build $@

$(DLL): $(RENDERER_C) $(wildcard src/renderer/*.h) $(GEN)/shaders.h $(GEN)/eeplus_renderer.def $(HEADERS) Makefile
	$(CC) -O2 $(WARN) -Wno-missing-field-initializers -std=gnu11 $(INC) -shared -o $@ $(RENDERER_C) $(GEN)/eeplus_renderer.def \
		-ld3d11 -ldxguid -lgdi32 -luser32 -lwinmm -lws2_32 -static-libgcc -s

$(GEN)/launcher.res: src/launcher/launcher.rc $(GEN)/launcher.manifest src/launcher/eeplus.ico $(HEADERS) Makefile
	$(WINDRES) $(INC) -Isrc/launcher $< -O coff -o $@

$(BUILD)/launcher.done: $(LAUNCHER_C) $(wildcard src/launcher/*.inc src/launcher/*.h src/third_party/*.h) $(GEN)/launcher.res $(HEADERS) Makefile
	$(CC) -O2 $(WARN) -municode -std=gnu11 $(INC) -mwindows -o "$(LAUNCHER)" $(LAUNCHER_C) $(GEN)/launcher.res \
		-lgdi32 -luser32 -lole32 -loleaut32 -luuid -lshell32 -lwinhttp -lbcrypt -ladvapi32 -static-libgcc -s
	touch $@

# the interface data (BUILDING.md): finished parts are kept, and make -j8 data makes the parts side by side
data:
	$(MAKE) -f src/tools/data.mk OUT="$(or $(DATA),out/data)" PYTHON="$(PYTHON)"

# the package Setup carries: the programs plus the interface data made from your own game (BUILDING.md)
package: all
	$(PYTHON) src/package.py --build $(BUILD) --out "$(BUILD)/pkg/$(call name,EEP_TOOLS_DIR)" --data "$(DATA)"

PKG ?= $(BUILD)/pkg/$(call name,EEP_TOOLS_DIR)
setup: $(GEN)/product.nsh
	$(MAKENSIS) -V2 "-DGEN=$(abspath $(GEN))" "-DPKG=$(abspath $(PKG))" "-DOUT=$(CURDIR)/$(SETUP)" src/setup/setup.nsi

release:
	tools/release/stage.sh "$(SETUP)"

clean:
	rm -rf $(BUILD)

# ---------------------------------------------------------------- checks
tree-check paths-check names-check look-check docs-check:
	$(PYTHON) tools/ci/checks.py $@
package-test: all
	$(PYTHON) tools/ci/package_test.py
# Setup itself, from the made-up package: it refuses a folder with Re-Vision; it installs, updates and removes
setup-check: package-test
	$(MAKE) setup PKG="$(BUILD)/package-test/$(call name,EEP_TOOLS_DIR)" SETUP="$(BUILD)/package-test/EE Plus Test Setup.exe"
	$(PYTHON) tools/ci/setup_check.py
# the install scripts on made-up game folders: install, break off, repeat, uninstall
install-test: package-test
	$(PYTHON) tools/ci/install_test.py $(ONLY)
# every shader compiles, is in the DLL and draws what it should
shader-check: $(DLL)
	$(PYTHON) tools/ci/shaders.py check $(GEN)/shaders.h $(DLL) $(RENDERER_C)
test: test-python test-c
test-python:
	EEP_DATS=tests/fixtures/dats $(PYTHON) -m pytest -q -p no:cacheprovider tests/python
test-c: $(GEN)/shaders.h shader-check
	$(PYTHON) tools/ci/run_c_tests.py $(RENDERER_C)
prove-checks:
	$(PYTHON) tools/ci/prove_checks.py
lint-baseline:
	$(PYTHON) tools/ci/lint.py --baseline
lint:
	$(PYTHON) tools/ci/lint.py
game-smoke: all
	$(PYTHON) tools/ci/game_smoke.py
# four jobs of every match, timed in 3.10.0 and now
bench: $(GEN)/shaders.h
	$(PYTHON) tools/ci/bench.py

ifdef EEP_IN_IMAGE
check: tree-check paths-check names-check look-check docs-check all setup-check install-test test lint prove-checks
else
check:
	tools/ci/pierre.sh check
endif
