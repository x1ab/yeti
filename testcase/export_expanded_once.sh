#!/bin/sh
#
# An exported recursive variable is expanded once for each recipe, and never
# without a target, as even that can have side effects (or be an error).

mk="$@"

cat <<'EOF' > Makefile
export COUNTED = $(shell echo '$@' >> log; echo '$@')
export GUARDED = $(if $@,<$@>,$(error no target))
export COMMON = $(X)'$(X)
X = x

test: up-to-date no-recipe other
	@echo "$$COUNTED $$GUARDED $$COMMON"
	@echo again "$$COUNTED"
no-recipe:
up-to-date:
	@echo not reached
other:
	@echo "$$COUNTED $$GUARDED $$COMMON"
EOF

touch up-to-date
${mk} 2>&1
if [ -e ninja.sh ]; then
  ./ninja.sh -j1 --quiet 2>&1
  # The same value for every recipe is only there once.
  if grep -q COMMON= build.ninja || ! grep -q COMMON env.sh; then
    echo "COMMON isn't in env.sh"
  fi
fi
cat log
