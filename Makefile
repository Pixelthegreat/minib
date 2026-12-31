CC ?= cc
CFLAGS += -g
LDFLAGS +=

PROGRAMS += minibpp minibc1

.PHONY: all pre

all: pre bin/minibc $(PROGRAMS:%=bin/%)

pre:
	@mkdir -pv bin

bin/minibc: src/minibc.sh
	@cp -v src/minibc.sh bin/minibc
	@chmod +x bin/minibc

$(PROGRAMS:%=bin/%): bin/%: src/%.c
	@echo CCLD $@
	@$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)
