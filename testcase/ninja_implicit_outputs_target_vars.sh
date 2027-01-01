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

mk="$@"

# The values can use the other variables of the target, and the automatic ones.
cat <<'EOF' > Makefile
BASE = global
V = global

all: parser.c

parser.c: BASE = $(basename $@)
parser.c: V = target
parser.c: .KATI_IMPLICIT_OUTPUTS = $(BASE).h $(foreach V,a b,$(V)-$(<:.y=.inc))
parser.c: .KATI_VALIDATIONS = check-$(BASE)
parser.c: parser.y
	echo '$(BASE) $(V)'

check-parser:
	echo '$@'
EOF
touch parser.y

targets="parser.c check-parser"
if echo "${mk}" | grep kati > /dev/null; then
  mk="${mk} --use_ninja_validations"
fi
${mk} -j1 ${targets}
if [ -e ninja.sh ]; then
  for out in parser.h a-parser.inc b-parser.inc; do
    if ! grep '^build parser.c' build.ninja | grep -q " $out\b"; then
      echo "missing implicit output: $out"
    fi
  done
  if ! grep -A3 '^build parser.c' build.ninja | grep -q '|@ check-parser$'; then
    echo "missing validation"
  fi
  ./ninja.sh -j1 -w dupbuild=err ${targets}
fi
