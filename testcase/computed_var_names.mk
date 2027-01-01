# What comes from a variable is always a part of the name, even if it has a space
# or looks like a modifier. And the value of an exported variable must only be
# evaluated once.

with_space = a b
with_modifier = override V

test: $(with_space) = ok
test: export $(with_space)2 = ok
test: $(with_modifier) = ok

export ONCE != echo $(shell echo once >> count)ok
export ONCE_SIMPLE := $(shell echo once >> count2)ok
override export ONCE_OVERRIDE := $(shell echo once >> count3)ok
names = LIST1 LIST2
LIST1 = list1
LIST2 = list2
export $(names)
export define DEFINED
defined
endef

test:
	echo '[$(a b)] [$(a b2)] [$(V)] [$(override V)]'
	echo "[$$ONCE] [$$ONCE_SIMPLE] [$$ONCE_OVERRIDE] [$$LIST1] [$$LIST2] [$$DEFINED]"
	cat count count2 count3
