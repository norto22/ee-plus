# make data: everything src/package.py reads, made from your own copy of the game into $(OUT).
# Needs EEP_GAME, EEP_DATS and EEP_SR_MODELS (src/paths.py). EEP_UNPACKED is made from the game's Data/data.ssa
# when it is not set. A finished part leaves a file in $(OUT)/.done and is not made again.
PARTS = 1 2 3 4 5 6 7 8
N     = $(words $(PARTS))
DONE  = $(OUT)/.done
SIZES = $(foreach s,1920x1080 2560x1440 3440x1440 3840x2160,$(foreach h,100 115 130,$(s)_$(h)))
# one thread for each part: they run side by side
export OPENCV_FOR_THREADS_NUM = 1
export OPENBLAS_NUM_THREADS = 1

ifndef EEP_UNPACKED
export EEP_UNPACKED = $(abspath $(OUT))/../unpacked
UNPACK = $(DONE)/unpacked
endif

.PHONY: all
.DELETE_ON_ERROR:
all: $(SIZES:%=$(DONE)/screen_%) $(DONE)/civ-light $(PARTS:%=$(DONE)/hd_%) $(PARTS:%=$(DONE)/buttons_%) $(DONE)/rules $(DONE)/modes

$(DONE):
	mkdir -p $@
$(DONE)/unpacked: | $(DONE)
	$(PYTHON) src/ssa.py "$(EEP_GAME)/Data/data.ssa" "$(EEP_UNPACKED)" 4
	touch $@
$(DONE)/screen_%: $(UNPACK) | $(DONE)
	$(PYTHON) src/build_mod.py "$(OUT)/screen/$(subst _,/,$*)" --theme epoch --screen $(firstword $(subst _, ,$*)) \
		--hud $(patsubst 1%,1.%,$(lastword $(subst _, ,$*)))
	touch $@
$(DONE)/civ-light: $(UNPACK) | $(DONE)
	EEP_CIV_LIGHT=1 $(PYTHON) src/build_mod.py "$(OUT)/civ-light" --theme epoch
	touch $@
$(PARTS:%=$(DONE)/hd_%): $(DONE)/hd_%: $(UNPACK) | $(DONE)
	$(PYTHON) src/hdtex.py "$(OUT)/hd" icons,world $$(($* - 1))/$(N)
	touch $@
# the buttons that have no Ultra HD texture: only known when those are all there
$(PARTS:%=$(DONE)/buttons_%): $(DONE)/buttons_%: $(PARTS:%=$(DONE)/hd_%)
	$(PYTHON) src/tools/gen_hdicons.py "$(OUT)/buttons" "$(OUT)/hd" $$(($* - 1))/$(N)
	touch $@
$(DONE)/rules: $(UNPACK) | $(DONE)
	$(PYTHON) src/rules/rules_mod.py "$(EEP_UNPACKED)/db/dbtechtree.dat" "$(OUT)/rules/dbtechtree.dat"
	touch $@
$(DONE)/modes: | $(DONE)
	$(PYTHON) src/tools/make_modes.py "$(OUT)/modes" "$(EEP_GAME)/Data/Random Map Scripts/Common"
	touch $@
