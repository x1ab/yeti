#!/bin/bash
#
# Targets must be rebuilt in the same run if their prerequisites get updated, or
# don't exist as files. (The rest of the tests mostly build from scratch.)

set -e

mk="$@"

cat <<'EOF' > Makefile
all: chain same force never phony phony_norecipe norecipe orderonly

chain: chain.o
	@echo link $?; touch $@
%.o: %.c
	@echo compile $<; touch $@

# A recipe that leaves the file alone:
same: same.h
	@echo FAIL; touch $@
same.h: chain.c
	@echo check $@

force: FORCE
	@echo force; touch $@
FORCE:

never: never_created
	@echo never; touch $@
never_created:
	@echo not creating $@

phony: p1
	@echo phony; touch $@
phony_norecipe: p2
	@echo phony_norecipe; touch $@
.PHONY: p1 p2
p1:
	@echo p1
p2:

norecipe: norecipe.h
	@echo FAIL; touch $@
norecipe.h: chain.c

# Order-only prerequisites are updated, too, but that doesn't affect the target:
orderonly: | dir p1 orderonly.h
	@echo FAIL; touch $@
dir:
	@echo mkdir; mkdir $@
orderonly.h: chain.c
	@echo update $@; touch $@
EOF

old() { touch -t "20200101000$1" "${@:2}"; }

old 1 same.h norecipe.h orderonly.h chain.o
old 2 chain same force never phony phony_norecipe norecipe orderonly
touch chain.c

echo "First run:"
${mk}
echo "Second run:"
${mk}
