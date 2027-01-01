#!/bin/sh

mk="$@"

# $* must be the same in a suffix rule as in the similar pattern rule.
mkdir -p dir
cat <<'EOF' > Makefile
test: x.o dir/y.o z.b.o

x.o: .KATI_IMPLICIT_OUTPUTS = $*.d
dir/y.o: .KATI_IMPLICIT_OUTPUTS = $*.d
# With another rule, without a recipe
z.b.o: z.h

.c.o:
	@echo '$@ from $<: $* $(*D) $(*F)'
	@touch $@ $*.d
x.c dir/y.c z.b.c:
	@touch $@
z.h:
	@touch $@
EOF

${mk} -j1 2>&1
if [ -e ninja.sh ]; then
  ./ninja.sh -j1 -w dupbuild=err | grep from
  for i in 'x.o | x.d: rule[0-9]* x.c' 'dir/y.o | dir/y.d: rule[0-9]* dir/y.c'; do
    grep -qx "build $i" build.ninja || echo "missing in build.ninja: $i"
  done
fi
