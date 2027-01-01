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

# The command line wins over the makefile, also over the target-specific
# variables, unless those are set with `override'.
cat <<'EOF' > Makefile
GLOBAL_APPEND += makefile
OVERRIDE = makefile
override OVERRIDE += override
OVERRIDE += ignored
override export OVERRIDE_EXPORT += makefile

test: a.x b.x

%.x: PATTERN = pattern
%.x: override PATTERN_OVERRIDE += pattern

a.x: SET = target
a.x: SIMPLE := target
a.x: APPEND += target
a.x: COND ?= target
a.x: override OVERRIDDEN = target
a.x: override OVERRIDE_APPEND += target
a.x: override OVERRIDE_APPEND += target2
a.x: override OVERRIDE_FIRST := target
a.x: OVERRIDE_FIRST += ignored
a.x: NOT_ON_COMMAND_LINE = target
# These depend on the command line already while the makefile is read.
a.x: IGNORED = ignored
a.x: IGNORED_EARLY := $(IGNORED)
a.x: override IGNORED += override
a.x: IGNORED_EARLY2 := $(IGNORED)
a.x: APPEND_EARLY := $(APPEND)

%.x:
	@echo '$@: [$(GLOBAL_APPEND)] [$(OVERRIDE)]'
	@echo '$@: [$(PATTERN)] [$(PATTERN_OVERRIDE)]'
	@echo '$@: [$(SET)] [$(SIMPLE)] [$(APPEND)] [$(COND)]'
	@echo '$@: [$(OVERRIDDEN)] [$(OVERRIDE_APPEND)] [$(OVERRIDE_FIRST)]'
	@echo '$@: [$(IGNORED)] [$(IGNORED_EARLY)] [$(IGNORED_EARLY2)] [$(APPEND_EARLY)]'
	@echo "$@: [$(OVERRIDE_EXPORT)] [$$OVERRIDE_EXPORT]"
	@echo '$@: [$(NOT_ON_COMMAND_LINE)] $(origin SET) $(origin OVERRIDDEN)'
EOF

run() {
  ${mk} "$@"
  if [ -e ninja.sh ]; then
    ./ninja.sh -j1
  fi
}

run GLOBAL_APPEND=cl OVERRIDE=cl PATTERN=cl \
    PATTERN_OVERRIDE=cl SET='cl-$@' SIMPLE=cl APPEND:=cl COND=cl \
    OVERRIDDEN=cl OVERRIDE_APPEND=cl OVERRIDE_FIRST=cl \
    IGNORED='cl-$@' OVERRIDE_EXPORT=cl
run
