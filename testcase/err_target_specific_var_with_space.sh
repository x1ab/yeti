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

# GNU make takes all these words as prerequisites, Yeti has a better message.
# It must be an error in any case, not a variable with a strange name.
cat <<'EOF' > Makefile
test: foo bar = FAIL
test:
	@echo FAIL
EOF

if ${mk} 2>&1 | grep -q -e "No rule to make target 'foo'" -e "invalid variable name 'foo bar'"; then
  echo PASS
fi
