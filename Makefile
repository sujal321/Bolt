PROJECT := bolt
BIN_DIR := bin
OBJ_DIR := build
PREFIX ?= /usr/local

CC ?= cc
CPPFLAGS ?= -Iinclude -D_POSIX_C_SOURCE=200809L
CFLAGS ?= -std=c11 -O2 -g
CFLAGS += -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wformat=2 -Wundef -Werror
LDFLAGS ?=
LDLIBS ?=

SOURCES := main.c src/commands.c src/fs.c src/util.c
OBJECTS := $(SOURCES:%.c=$(OBJ_DIR)/%.o)
DEPS := $(OBJECTS:.o=.d)
TARGET := $(BIN_DIR)/$(PROJECT)

.PHONY: all clean install uninstall test

all: $(TARGET)

$(TARGET): $(OBJECTS) | $(BIN_DIR)
	$(CC) $(LDFLAGS) -o $@ $(OBJECTS) $(LDLIBS)

$(OBJ_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BIN_DIR):
	mkdir -p $@

test: $(TARGET)
	sh ./tests/smoke.sh $(TARGET)

install: $(TARGET)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 0755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/$(PROJECT)

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(PROJECT)

clean:
	rm -rf $(BIN_DIR) $(OBJ_DIR)

-include $(DEPS)
