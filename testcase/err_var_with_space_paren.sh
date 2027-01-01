#!/bin/sh
#
# Spaces are also invalid in a variable name if they're in parentheses, or after
# a backslash, except in a variable reference.

mk="$@"

try() {
  printf '%s\n' "$1" > Makefile
  cat <<'EOF' >> Makefile
all:
	@echo '[$(foo(bar)] [$(foox y)]'
EOF
  ${mk} > out 2>&1
  if grep -q -e 'missing separator' -e 'invalid variable name' out; then
    echo "rejected: $1"
  else
    echo "accepted: $1"
    if [ -e ninja.sh ]; then
      ./ninja.sh --quiet
    else
      cat out
    fi
  fi
}

try 'foo(bar baz) = hi'
try 'foo{bar baz} = hi'
try 'foo\ bar = hi'
try 'foo(bar $(x) = hi'
try 'foo(bar = hi'
try 'foo$(subst a,x y,a) = hi'
try 'foo${subst a,x y,a} = hi)'
