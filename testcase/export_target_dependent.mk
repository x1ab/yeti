# The value of an exported variable can depend on the target, even if it's a
# global one. It must be expanded for each recipe.

A = global
export INDIRECT = <$(A)>
export TARGET = $@
export STEM_AND_INPUTS = $* $^
export SHELL_OUTPUT = $(shell printf 'a  b\nc\n') '
export INDEPENDENT = $(SIMPLE)
export UNAFFECTED := $(A) $@
SIMPLE := x
export UNSET = 1
unexport UNSET
export IN_BOTH = global

show = echo "[$$INDIRECT] [$$TARGET] [$$STEM_AND_INPUTS] [$$SHELL_OUTPUT] [$$INDEPENDENT] [$$UNAFFECTED] [$$UNSET] [$$IN_BOTH]"

test: A = target
test: IN_BOTH = target $(A)
test: child.x other
	$(show)

other: A = other
other:
	$(show)

child.x: in
%.x:
	$(show)
in:
	touch in
