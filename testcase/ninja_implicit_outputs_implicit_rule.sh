#!/bin/sh
#
# Copyright 2016 Google Inc. All rights reserved
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http:#www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.


mk="$@"

# These must also work if the recipe comes from an implicit rule.
cat <<'EOF' > Makefile
%.x: V = pattern

all: a.x b.x c.o chain1.z better.w use_linked stale.v

a.x: .KATI_IMPLICIT_OUTPUTS = $@.side $(V)-$*.side
a.x: .KATI_VALIDATIONS = $@.check
# With another rule, without a recipe
b.x: input
b.x: .KATI_IMPLICIT_OUTPUTS = $(@:.x=.side)
# Suffix rule
c.o: .KATI_IMPLICIT_OUTPUTS = $(<:.c=.d)
.c.o:
	echo '$@ from $<'

# The implicit rules need the implicit outputs of other targets, which come
# later in any order.
chain1.z: .KATI_IMPLICIT_OUTPUTS = chain1.side
chain2.z: .KATI_IMPLICIT_OUTPUTS = chain2.side
chain3.y: .KATI_IMPLICIT_OUTPUTS = chain3.side
%1.z: %2.side
	touch $@ $*1.side
%2.z: %3.side
	touch $@ $*2.side
%.y:
	touch $@ $*.side

# The first rule is used only because of an implicit output of a later target,
# so the other variables must also be from that one.
better.w: .KATI_IMPLICIT_OUTPUTS = $<.extra
z.y: .KATI_IMPLICIT_OUTPUTS = z.side
%.w: z.side
	touch $@ $<.extra
%.w: fallback
	touch $@ $<.extra
fallback:
	touch $@

# The recipe needs a chain of implicit rules.
linked.exe: .KATI_IMPLICIT_OUTPUTS = $<.map
use_linked: linked.exe linked.obj.map
	touch $@
%.exe: %.obj
	touch $@ $<.map
%.obj: %.src
	touch $@

# The rule for the intermediate file (stale.u) is also used only because of an
# implicit output of a later target.
stale.v: .KATI_IMPLICIT_OUTPUTS = stale.v.side
%.v: %.u
	touch $@ $@.side
%.u: z.side
	touch $@
%.u: fallback
	touch $@

# Nothing can build it, so this has no effect.
unknown: .KATI_VALIDATIONS = a.x.check

%.x:
	echo '$@ $(V)'
a.x.check:
	@true
input c.c linked.src:
	touch $@
EOF

targets="all a.x.check"
if echo "${mk}" | grep kati > /dev/null; then
  mk="${mk} --use_ninja_validations"
fi
${mk} -j1 ${targets} 2>/dev/null
if [ -e ninja.sh ]; then
  check() {
    if ! grep -qx "build $1" build.ninja; then
      echo "missing in build.ninja: $1"
    fi
  }
  check 'a.x | a.x.side pattern-a.side: rule[0-9]* *|@ a.x.check'
  check 'b.x | b.side: rule[0-9]* input'
  check 'c.o | c.d: rule[0-9]* c.c'
  check 'chain1.z | chain1.side: rule[0-9]* chain2.side'
  check 'chain2.z | chain2.side: rule[0-9]* chain3.side'
  check 'chain3.y | chain3.side: rule[0-9]*'
  check 'linked.exe | linked.obj.map: rule[0-9]* linked.obj'
  check 'linked.obj: rule[0-9]* linked.src'
  check 'stale.v | stale.v.side: rule[0-9]* stale.u'
  check 'stale.u: rule[0-9]* z.side'
  check 'better.w | z.side.extra: rule[0-9]* z.side'
  ./ninja.sh -j1 -w dupbuild=err ${targets}
fi
