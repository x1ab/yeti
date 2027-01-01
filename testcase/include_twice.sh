#!/bin/sh
#
# The same line can mean something else when the file is included again.

mk="$@"

cat <<'EOF' > part.mk
$(R)
	@echo := $(N)
ifeq ($(N),1)
V += one
	else
V += else$(N)
endif
define D
$(N)
endef
export E = $(N)
$(eval M += $$(N)$(N))
EOF

cat <<'EOF' > Makefile
all: first second

N := 1
R = first:
include part.mk
N := 2
R = second:
include part.mk
# Now the recipe is an assignment.
N := 3
R = third: X = y
include part.mk

all:
	@echo '[$(V)] [$(M)] [$(D)] [$(E)] [$(@echo)]'
EOF

${mk} all 2>&1
if [ -e ninja.sh ]; then
  ./ninja.sh --quiet -j1 all
fi
