# In Ninja mode, $(shell) and $? are left to the shell. But only those, not
# anything else in the value.

test: input1 input2
test: export SHELL_OUTPUT = $(shell printf "it's"' \\$$HOME')
test: export MIXED = it's "$$HOME" $(shell echo '(a)' "b  c"; echo d) `x` $$(y) '
test: export NEWER = <$?>
test: export LAST = last
test:
	echo "[$$SHELL_OUTPUT]"
	echo "[$$MIXED] [$$LAST]"
	echo "[$$NEWER]"
	echo $?

input1 input2:
	touch $@
