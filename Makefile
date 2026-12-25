# Convenience wrapper around CMake.
#   make regfile   build and run only the register-file tests (same for memory, alu, multiplier, divider, decode, control, cpu, pipeline, asm)
#   make test      run every unit's tests, then print which units failed
#   make probe     print what decode() returns for WORD=0x... (default 0x2237FFF1)
#   make probe-asm run one line through the assembler, LINE='add $t2, $t0, $t1'
#   make tmas      build the assembler into build/tmas
#   make clean     delete the build directory

SHELL := /bin/bash

BUILD := build
UNITS := regfile memory alu multiplier divider decode control cpu pipeline asm

.PHONY: all test clean configure probe probe-asm tmas $(UNITS)

all: test

configure:
	@cmake -S . -B $(BUILD) > /dev/null

# Build quietly: print the full log only if the build fails, otherwise only warnings.
$(UNITS): configure
	@cmake --build $(BUILD) --target test_$@ > $(BUILD)/build_$@.log 2>&1 || (cat $(BUILD)/build_$@.log; exit 1)
	@grep -A3 "warning:" $(BUILD)/build_$@.log || true
	@./$(BUILD)/test_$@

# Run every unit, even after one fails, then list the failures.
test: configure
	@failed=""; \
	for u in $(UNITS); do \
		$(MAKE) --no-print-directory $$u || failed="$$failed $$u"; \
		echo; \
	done; \
	if [ -n "$$failed" ]; then echo "FAILED:$$failed"; exit 1; else echo "ALL UNITS PASSED"; fi

# Print every field decode() returns, e.g. `make probe WORD=0x2237FFF1`
WORD ?= 0x2237FFF1
probe: configure
	@cmake --build $(BUILD) --target probe_decode > /dev/null
	@./$(BUILD)/probe_decode $(WORD)

# $(value LINE) so make doesn't eat the $ in $t0
probe-asm: configure
	@cmake --build $(BUILD) --target probe_asm > $(BUILD)/build_probe_asm.log 2>&1 || (cat $(BUILD)/build_probe_asm.log; exit 1)
	@./$(BUILD)/probe_asm '$(value LINE)'

tmas: configure
	@cmake --build $(BUILD) --target tmas > $(BUILD)/build_tmas.log 2>&1 || (cat $(BUILD)/build_tmas.log; exit 1)
	@echo "built $(BUILD)/tmas"

clean:
	rm -rf $(BUILD)
