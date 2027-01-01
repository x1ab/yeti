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

# The output of `!=' is a dependency of build.ninja, just like $(shell)'s.
cat <<'EOF' > Makefile
VAR != cat input
all:
	@echo '$(VAR)'
EOF

run() {
  ${mk} 2>/dev/null
  if [ -e ninja.sh ]; then ./ninja.sh; fi
}
echo one > input
run
echo two > input
run
