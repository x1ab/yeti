#!/bin/sh

mk="$@"

cat <<'EOF' > Makefile
test: a.order a.more a.chained.exe a.suffix a.same a.many a.builtin.o \
	b.single b.specific b.fallback b.optional b.replaced b.chain b.explicit

a.1 a.2 a.3 a.chained.1 a.chained.2 b.1 b.2 b.chain.1:
	@true

# Ambiguous:

%.order: %.1 ; @echo '$@ from $^'
%.order: %.2 ; @echo '$@ from $^'

# The second one can never be used.
%.more: %.1 ; @echo '$@ from $^'
%.more: %.1 | %.2 ; @echo '$@ from $^'

# The intermediate file is ambiguous.
%.exe: %.obj ; @echo '$@ from $^'
%.obj: %.1 ; @echo '$@ from $^'
%.obj: %.2 ; @echo '$@ from $^'

# It can't replace a rule with more targets.
%.same %.same2: %.1 ; @echo '$@ from $^'
%.same: %.1 ; @echo '$@ from $^'

%.many: %.1 ; @echo '$@ from $^'
%.many: %.missing ; @echo '$@ from $^'
%.many: %.2 ; @echo '$@ from $^'
%.many: %.3 ; @echo '$@ from $^'

%.suffix: %.1 ; @echo '$@ from $^'
.2.suffix: ; @echo '$@ from $^'

# Not ambiguous:

%.single: %.1 ; @echo '$@ from $^'
%.single: %.missing ; @echo '$@ from $^'

%.specific: %.1 ; @echo '$@ from $^'
b%.specific: b%.2 ; @echo '$@ from $^'

%.fallback: %.1 ; @echo '$@ from $^'
%.fallback: ; @echo '$@ from $^'

%.optional: %.1 %.2 ; @echo '$@ from $^'
%.optional: %.1 ; @echo '$@ from $^'

%.replaced: %.1 ; @echo '$@ from $^, wrong'
%.replaced: %.1 ; @echo '$@ from $^'

# The other one would need a longer chain.
%.chain: %.1 ; @echo '$@ from $^'
%.chain: %.chain2 ; @echo '$@ from $^'
%.chain2: %.1 ; @echo '$@ from $^'

b.explicit: b.1 ; @echo '$@ from $^'
%.explicit: %.1 ; @echo '$@ from $^'
%.explicit: %.2 ; @echo '$@ from $^'

# The built-in rule for the .c file doesn't count.
%.o: %.1 ; @echo '$@ from $^'
a.builtin.1 a.builtin.c:
	@true
EOF

if echo "${mk}" | grep -q kati; then
  # Off by default
  ${mk} -j1 2>&1 | grep warning
  ${mk} --warn -j1 2>stderr
  if [ -e ninja.sh ]; then
    ./ninja.sh -j1
  fi
  grep -v '^\*kati\*' stderr
else
  ${mk} -j1
  # It doesn't have this warning.
  cat <<'EOF'
Makefile:9: warning: more than one implicit rule fits `a.order', using this one (from: a.1)
Makefile:10: warning: ignoring this other rule for `a.order' (from: a.2)
Makefile:13: warning: more than one implicit rule fits `a.more', using this one (from: a.1)
Makefile:14: warning: ignoring this other rule for `a.more' (from: a.1 a.2)
Makefile:18: warning: more than one implicit rule fits `a.chained.obj', using this one (from: a.chained.1)
Makefile:19: warning: ignoring this other rule for `a.chained.obj' (from: a.chained.2)
Makefile:30: warning: more than one implicit rule fits `a.suffix', using this one (from: a.1)
Makefile:31: warning: ignoring this other rule for `a.suffix' (from: a.2)
Makefile:22: warning: more than one implicit rule fits `a.same', using this one (from: a.1)
Makefile:23: warning: ignoring this other rule for `a.same' (from: a.1)
Makefile:25: warning: more than one implicit rule fits `a.many', using this one (from: a.1)
Makefile:27: warning: ignoring this other rule for `a.many' (from: a.2)
Makefile:28: warning: ignoring this other rule for `a.many' (from: a.3)
EOF
fi
