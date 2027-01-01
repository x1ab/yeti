#!/bin/sh
#
# A syntax error in a recipe is only an error if that recipe has to run. Yeti
# also warns about it when it reads the makefile.

mk="$@"

run() {
  rm -f ninja.sh build.ninja
  ${mk} "$@" > out 2>&1 || { echo "failed"; return; }
  if [ -e ninja.sh ]; then
    grep -v warning: out
    ./ninja.sh "$@" > out2 2>&1 || echo "failed"
    cat out2 >> out
  fi
}

try() {
  echo "== $1"
  printf '%s\n' 'all: ; @echo ok' 'other:' '	@echo first' \
    "	@echo $1" "another: ; @echo $1" > Makefile

  run all
  grep -x ok out
  # All the recipes are generated here, but still not run.
  if [ -e ninja.sh ]; then
    ${mk} --gen_all_targets > /dev/null 2>&1 || echo "failed"
  fi
  if echo "${mk}" | grep kati > /dev/null; then
    for line in 4 5; do
      if ! grep -q "^Makefile:$line: warning: " out; then
        echo "no warning for line $line"
      fi
    done
  fi

  run other
  grep -x first out
  grep -o "Makefile:4: \*\*\* [a-z]* [a-z]*" out | sort -u
  run another
  grep -o "Makefile:5: \*\*\* [a-z]* [a-z]*" out | sort -u
}

try '$('
try '${x'
try '$(a:b'
try '$(a:b=c'
try '$(info x'
try '$(subst a,b)'
try '$(foo $(bar'

echo "== Not in a recipe"
cat <<'EOF' > Makefile
all: V = 1
	# This is a comment: $(
all: ; @echo '$(V)'
EOF
run all
grep -x 1 out

for v in '$(' '$(a:b' '$(a:b=c'; do
  printf '%s\n' "V := $v" 'all: ; @echo ok' > Makefile
  run all
  grep -o "Makefile:1: \*\*\* [a-z]* [a-z]*" out
done
