#!/bin/sh
#
# Whether the command line wins over a pattern-specific variable is decided when
# that's read, not when it's applied to a target.

mk="$@"

cat <<'EOF' > Makefile
%.x: BEFORE = pattern
%.x: override PATTERN += override
override BEFORE = global
override PATTERN = global
%.x: AFTER = pattern

test: a.x
	@echo '$@: [$(BEFORE)] [$(PATTERN)] [$(AFTER)]'
a.x:
	@echo '$@: [$(BEFORE)] [$(PATTERN)] [$(AFTER)]'
EOF

${mk} BEFORE=cl PATTERN=cl AFTER=cl
if [ -e ninja.sh ]; then
  ./ninja.sh -j1
fi
