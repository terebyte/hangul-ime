CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
BUILD := build

CORE := src/hangul.c src/engine.c

.PHONY: all test clean

all: $(BUILD)/libhangul-ime.so

# Built on the device (aarch64 Debian trixie). No link-time dependencies:
# libinput and xkbcommon functions are resolved with dlsym at run time.
$(BUILD)/libhangul-ime.so: $(CORE) src/api.c src/bridge.c src/*.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -D_GNU_SOURCE -fPIC -shared -fvisibility=hidden \
		-o $@ $(CORE) src/api.c src/bridge.c -ldl

$(BUILD)/test_engine: $(CORE) tests/test_engine.c src/*.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ $(CORE) tests/test_engine.c

test: $(BUILD)/test_engine
	./$(BUILD)/test_engine

clean:
	rm -rf $(BUILD)
