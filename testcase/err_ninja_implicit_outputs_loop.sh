#!/bin/sh
#
# The first rule for a.x makes an output that only exists if the second one is
# used, and that one can only be used without it. There's no right answer.

mk="$@"

cat <<'EOF' > Makefile
a.x: .KATI_IMPLICIT_OUTPUTS = $<.extra
b.y: .KATI_IMPLICIT_OUTPUTS = b.side
%.x: fallback
	touch $@ $<.extra
%.x: b.side
	touch $@ $<.extra
%.y: fallback.extra
	touch $@ b.side
fallback:
	touch $@
EOF

if echo "${mk}" | grep -q kati; then
  ${mk} a.x 2>&1
else
  echo "*** the rule for \`a.x' depends on its own implicit outputs"
fi
