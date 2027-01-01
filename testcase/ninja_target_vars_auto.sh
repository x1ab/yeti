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


set -e

log=stderr_log
mk="$@"

# $(info) in the variable must not add anything to the recipe of another target.
cat <<'EOF' > Makefile
test: a.o b.o
%.o: .KATI_DEPFILE = $(info in depfile)$*.d
%.o: .KATI_NINJA_POOL = $*_pool
%.o: .KATI_TAGS = tag_$@_$(<F)
%.o: %.c
	cp $< $@
	echo '$@: $< $*.h' > $*.d
EOF

touch a.c b.c a.h b.h

${mk} 2>${log}
if [ -e ninja.sh ]; then
  for t in a b; do
    rule=$(sed -n "s/^build $t\.o: \(rule[0-9]*\) .*/\1/p" build.ninja)
    if ! grep -A4 "^rule $rule\$" build.ninja | grep -qx " depfile = $t\.d"; then
      echo "wrong depfile for $t.o in build.ninja"
    fi
    if ! grep -A2 "^build $t\.o:" build.ninja | grep -qx " pool = ${t}_pool"; then
      echo "wrong pool for $t.o in build.ninja"
    fi
    if ! grep -A2 "^build $t\.o:" build.ninja | grep -qx " tags = tag_$t\.o_$t\.c"; then
      echo "wrong tags for $t.o in build.ninja"
    fi
  done
  if grep "command = " build.ninja | grep -q "in depfile"; then
    echo "text of \$(info) in .KATI_DEPFILE added to a recipe in build.ninja"
  fi
fi
