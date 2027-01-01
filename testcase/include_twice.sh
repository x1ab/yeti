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

# Here the same endef ends another define the second time.
cat <<'EOF' > part2.mk
$(R)
	define F
override define G
text
endef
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

R = unused:
include part2.mk
R =
include part2.mk

all:
	@echo '[$(V)] [$(M)] [$(D)] [$(E)] [$(@echo)] [$(strip $(F))] [$(G)]'
EOF

${mk} all 2>&1
if [ -e ninja.sh ]; then
  ./ninja.sh --quiet -j1 all
fi
