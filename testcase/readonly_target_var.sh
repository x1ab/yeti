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

# No crash, but an error message.
test_case() {
  printf 'all: V :=$= 1\nall: V %s 2\nall:;\n' "$1" > Makefile
  echo "Testcase: $1"
  if echo "${mk}" | grep -q "^make"; then
    # Make doesn't support $=
    echo "Makefile:2: *** cannot assign to readonly variable: V"
  else
    ${mk} 2>&1 && echo "Clean exit"
  fi
}

test_case "="
test_case ":="
test_case "+="
