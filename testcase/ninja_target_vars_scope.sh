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

# own.o sets the variables itself, inherited.o gets them from its parent,
# nested.o gets one of them only via another variable, and global.o has none.
# The recipes print the same values, for comparison with GNU make.
cat <<'EOF' > Makefile
DIR = global
NAME = $*
POOL = global_pool
FILE = $(DIR)/$(NAME).d

test: own.o parent nested.o global.o

own.o: DIR = own
own.o: NAME = $*-own
own.o: POOL = own_pool

parent: inherited.o
parent: DIR = parent
parent: NAME := name
parent: POOL = parent_pool

nested.o: DIR = $(SUB)/nested
nested.o: SUB = sub

%.o: .KATI_DEPFILE = $(FILE)
%.o: .KATI_NINJA_POOL = $(POOL)
%.o: .KATI_TAGS = $(DIR)-$@

%.o: %.c
	echo '$(FILE) $(POOL) $(DIR)-$@'
parent:
	echo '$(FILE) $(POOL) $(DIR)-$@'
EOF

touch own.c inherited.c nested.c global.c

${mk} 2>${log}
if [ -e ninja.sh ]; then
  check() {
    rule=$(sed -n "s/^build $1\.o: \(rule[0-9]*\) .*/\1/p" build.ninja)
    for line in " depfile = $2" " pool = $3" " tags = $4"; do
      if ! { grep -A4 "^rule $rule\$" build.ninja
             grep -A2 "^build $1\.o:" build.ninja; } | grep -qxF "$line"; then
        echo "missing for $1.o in build.ninja:$line"
      fi
    done
  }
  check own own/own-own.d own_pool own-own.o
  check inherited parent/name.d parent_pool parent-inherited.o
  check nested sub/nested/nested.d global_pool sub/nested-nested.o
  check global global/global.d global_pool global-global.o

  mv build.ninja kati.ninja
  cat <<EOF > build.ninja
pool own_pool
  depth = 1
pool parent_pool
  depth = 1
pool global_pool
  depth = 1
include kati.ninja
EOF
  ./ninja.sh -j1
fi
