# make data: everything src/package.py reads, made from your own copy of the game into $(OUT).
# Needs EEP_GAME, EEP_DATS and EEP_SR_MODELS (src/paths.py). EEP_UNPACKED is made from the game's Data/data.ssa
# when it is not set. A finished part leaves a file in $(OUT)/.done and is not made again, unless the script that
# makes it is newer (not so for the Ultra HD textures, which take hours: remove their files there to make them again).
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

# The Art of Conquest's menus and HUD, when EEP_AOC names your copy of it (the folder with EE-AOC.exe).
# Empire Earth's data is under its own, so both unpacked folders are needed.
AOC_DONE = $(if $(EEP_AOC),$(SIZES:%=$(DONE)/aoc_screen_%) $(DONE)/aoc_art $(PARTS:%=$(DONE)/aoc_hd_%) $(DONE)/aoc_wiki)
AOC_UNPACKED = $(abspath $(OUT))/../unpacked-aoc

.PHONY: all
.DELETE_ON_ERROR:
all: $(SIZES:%=$(DONE)/screen_%) $(DONE)/art $(PARTS:%=$(DONE)/hd_%) $(PARTS:%=$(DONE)/buttons_%) $(DONE)/rules $(DONE)/modes $(DONE)/wiki $(AOC_DONE)

$(DONE):
	mkdir -p $@
$(DONE)/unpacked: | $(DONE)
	$(PYTHON) src/ssa.py "$(EEP_GAME)/Data/data.ssa" "$(EEP_UNPACKED)" 4
	touch $@
$(DONE)/screen_%: src/build_mod.py src/dropdowns.py src/civ_font.py src/editor_ground.py src/art.py src/widescreen.py $(UNPACK) | $(DONE)
	$(PYTHON) src/build_mod.py "$(OUT)/screen/$(subst _,/,$*)" --screen $(firstword $(subst _, ,$*)) \
		--hud $(patsubst 1%,1.%,$(lastword $(subst _, ,$*)))
	touch $@
$(DONE)/unpacked_aoc: | $(DONE)
	$(PYTHON) src/ssa.py "$(EEP_AOC)/Data/data.ssa" "$(AOC_UNPACKED)" 4
	touch $@
$(DONE)/aoc_screen_%: src/build_mod.py src/dropdowns.py src/civ_font.py src/editor_ground.py src/art.py src/widescreen.py $(UNPACK) $(DONE)/unpacked_aoc | $(DONE)
	EEP_UNPACKED_AOC="$(AOC_UNPACKED)" EEP_GAME="$(EEP_AOC)" $(PYTHON) src/build_mod.py "$(OUT)/aoc/screen/$(subst _,/,$*)" \
		--screen $(firstword $(subst _, ,$*)) --hud $(patsubst 1%,1.%,$(lastword $(subst _, ,$*)))
	touch $@
# its own textures upscaled, and the names of all of them: Empire Earth's sharper pictures of the same name stay out there
$(PARTS:%=$(DONE)/aoc_hd_%): $(DONE)/aoc_hd_%: $(DONE)/unpacked_aoc | $(DONE)
	mkdir -p "$(OUT)/aoc" && ls "$(AOC_UNPACKED)/textures" > "$(OUT)/aoc/own-$*.txt" && mv "$(OUT)/aoc/own-$*.txt" "$(OUT)/aoc/own.txt"
	EEP_UNPACKED="$(AOC_UNPACKED)" $(PYTHON) src/hdtex.py "$(OUT)/aoc/hd" icons,world $$(($* - 1))/$(N)
	touch $@
$(DONE)/aoc_art: src/art.py $(UNPACK) $(DONE)/unpacked_aoc | $(DONE)
	EEP_UNPACKED_AOC="$(AOC_UNPACKED)" $(PYTHON) src/art.py "$(OUT)/aoc/art"
	touch $@
$(DONE)/art: src/art.py $(UNPACK) | $(DONE)
	$(PYTHON) src/art.py "$(OUT)/art"
	touch $@
$(PARTS:%=$(DONE)/hd_%): $(DONE)/hd_%: $(UNPACK) | $(DONE)
	$(PYTHON) src/hdtex.py "$(OUT)/hd" icons,world $$(($* - 1))/$(N)
	touch $@
# the buttons that have no Ultra HD texture: only known when those are all there
$(PARTS:%=$(DONE)/buttons_%): $(DONE)/buttons_%: $(PARTS:%=$(DONE)/hd_%)
	$(PYTHON) src/tools/gen_hdicons.py "$(OUT)/buttons" "$(OUT)/hd" $$(($* - 1))/$(N)
	touch $@
$(DONE)/rules: src/rules/rules_mod.py $(UNPACK) | $(DONE)
	$(PYTHON) src/rules/rules_mod.py "$(EEP_UNPACKED)/db/dbtechtree.dat" "$(OUT)/rules/dbtechtree.dat"
	touch $@
# the wiki's pictures are the Ultra HD ones where there are any
$(DONE)/wiki: src/tools/gen_wiki.py src/tools/wiki_links.py src/tools/wiki_pictures.py src/tools/wiki_records.py $(DONE)/rules $(PARTS:%=$(DONE)/hd_%)
	$(PYTHON) src/tools/gen_wiki.py "$(OUT)/wiki" "$(OUT)/rules/dbtechtree.dat" "$(OUT)/hd"
	touch $@
# The Art of Conquest's own wiki, from its own data: EE+ changes none of its rules
$(DONE)/aoc_wiki: src/tools/gen_wiki.py src/tools/wiki_links.py src/tools/wiki_pictures.py src/tools/wiki_records.py $(UNPACK) $(DONE)/unpacked_aoc \
		$(PARTS:%=$(DONE)/hd_%) $(PARTS:%=$(DONE)/aoc_hd_%)
	EEP_UNPACKED="$(AOC_UNPACKED)" $(PYTHON) src/tools/gen_wiki.py --aoc "$(OUT)/aoc/wiki" "$(AOC_UNPACKED)/db/dbtechtree.dat" "$(OUT)/aoc/hd" \
		"$(EEP_UNPACKED)" "$(OUT)/hd"
	touch $@
$(DONE)/modes: src/tools/make_modes.py | $(DONE)
	$(PYTHON) src/tools/make_modes.py "$(OUT)/modes" "$(EEP_GAME)/Data/Random Map Scripts/Common"
	touch $@
