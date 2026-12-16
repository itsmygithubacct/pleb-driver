# Shared build fragments define internal archive targets; bare `make` must
# still build the runnable game.
.DEFAULT_GOAL := all

CC      ?= cc
KILIX_GAME_KIT_DIR ?= third_party/kilix-game-kit
include $(KILIX_GAME_KIT_DIR)/mk/game-kit.mk
override CPPFLAGS += -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L \
	$(KILIX_GAME_KIT_CPPFLAGS)
CFLAGS  ?= -O2 -Wall -Wextra -std=c11
LDLIBS   = $(KILIX_GAME_KIT_LDLIBS)

SRC = src/main.c src/game.c src/road.c src/pilot.c src/profile.c src/menu.c \
      src/render.c src/scene3d.c src/sky.c src/track.c src/scenery.c src/car.c \
      src/type.c src/ui.c src/term.c src/sound.c src/tune.c src/checks.c
OBJ = $(SRC:.c=.o)
BIN = pleb-driver

all: $(BIN)

$(BIN): $(OBJ) $(KILIX_GAME_KIT_LIB)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJ) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

src/%.o: src/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

-include $(OBJ:.o=.d)

RULES_OBJ = $(filter-out src/main.o src/term.o src/checks.o,$(OBJ))
tests/rules: tests/rules.c $(RULES_OBJ) $(KILIX_GAME_KIT_LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Isrc -o $@ $^ $(LDLIBS)

test: $(BIN) tests/rules
	./$(BIN) --input-test
	./$(BIN) --selftest 1337 36000
	./$(BIN) --sound-test
	./tests/rules
	@set -e; out=$$(mktemp -d .drive-XXXXXXXX); \
	trap 'rm -rf "$$out"' EXIT; \
	(cd "$$out" && ../$(BIN) --render-test 42 640 400)

test-terminal: $(BIN)
	python3 tests/terminal.py ./$(BIN)

clean:
	rm -f $(OBJ) $(OBJ:.o=.d) $(BIN) tests/rules

.PHONY: all test test-terminal clean
