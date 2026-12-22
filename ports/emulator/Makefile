# MorseOS emulator. The sources come from bundle.ini through tools/bundle.py, like the firmware:
# the portable tree at the top of the repository, with this port's modules laid over it.
# BUNDLE=watch.ini builds another manifest, in its own build-watch/ and _gen-watch/.
CC     ?= gcc
BUNDLE ?= bundle.ini
SUFFIX := $(if $(filter bundle.ini,$(BUNDLE)),,-$(basename $(notdir $(BUNDLE))))
BUILD  := build$(SUFFIX)
GEN    := _gen$(SUFFIX)
BIN    := $(BUILD)/morseos-emu

.DEFAULT_GOAL := $(BIN)

TOP    := ../..
MODULE_INIS := $(wildcard $(addsuffix /*/*/module.ini,. $(TOP)))

include $(GEN)/bundle.mk

$(GEN)/bundle.mk: $(BUNDLE) $(TOP)/tools/bundle.py $(MODULE_INIS)
	python3 -I $(TOP)/tools/bundle.py --port . $(TOP) $(BUNDLE) $(GEN)

GTK_CFLAGS := $(shell pkg-config --cflags gtk+-3.0)
GTK_LIBS   := $(shell pkg-config --libs gtk+-3.0)

CFLAGS += -std=gnu11 -O1 -g -Wall -MMD -MP -pthread -Iemulator/hal -Iemulator -I$(GEN) $(addprefix -I,$(MOS_INC))

SRC := $(MOS_SRC) $(GEN)/apps.c emulator/emu_core.c emulator/emu_script.c emulator/main.c emulator/gui.c
# sources from the portable tree build under build/top/, the port's under build/
OBJ := $(patsubst $(TOP)/%.c,$(BUILD)/top/%.o,$(filter $(TOP)/%,$(SRC))) \
       $(patsubst %.c,$(BUILD)/%.o,$(filter-out $(TOP)/%,$(SRC)))

$(BIN): $(OBJ)
	$(CC) -pthread -o $@ $^ $(GTK_LIBS)

$(BUILD)/emulator/main.o $(BUILD)/emulator/gui.o: CFLAGS += $(GTK_CFLAGS)

$(BUILD)/top/%.o: $(TOP)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

.PHONY: run test test-watch chess-test clean
run: $(BIN)
	$(BIN)

test: $(BIN)
	@mkdir -p $(BUILD)/shots
	$(BIN) --headless --script tests/smoke.emu > $(BUILD)/smoke.log || { cat $(BUILD)/smoke.log; exit 1; }
	$(BIN) --headless --script tests/chess.emu > $(BUILD)/chess.log || { cat $(BUILD)/chess.log; exit 1; }
	@echo "smoke test OK, schermate in $(BUILD)/shots"

# the watch-only bundle: make BUNDLE=watch.ini test-watch
test-watch: $(BIN)
	@mkdir -p $(BUILD)/shots
	$(BIN) --headless --script tests/watch.emu > $(BUILD)/watch.log || { cat $(BUILD)/watch.log; exit 1; }
	@echo "watch test OK, schermate in $(BUILD)/shots"

# lib/chess_engine on the host: perft of the standard positions, a mate in one, a timed search
chess-test:
	@mkdir -p $(BUILD)
	$(CC) -O2 -Wall -W -std=gnu11 -Iemulator/hal -I$(TOP)/lib/chess_engine -include stdint.h \
		$(TOP)/lib/chess_engine/chess.c $(TOP)/lib/chess_engine/test/perft.c -o $(BUILD)/chess-perft
	$(BUILD)/chess-perft

clean:
	rm -rf build build-* _gen _gen-*

-include $(OBJ:.o=.d)
