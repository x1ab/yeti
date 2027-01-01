# The values that an immediate assignment sees while the makefile is read aren't
# the same as in the recipe: not those of the patterns and the parents.

V = global
SIMPLE := global
SET = global
T = text
name_with_modifier = override N

test: a.x child
	echo '[$(V)] [$(V_early)] [$(V_early2)] [$(value V)]'
	echo '[$(SIMPLE)] [$(SIMPLE_early)] [$(SET)] [$(SET_early)] [$(value SET)]'
	echo '[$(NEW)] [$(NEW_early)] [$(NEW_early2)] [$(flavor NEW)] [$(value NEW)]'
	echo '[$(PRIVATE)] [$(WAS_PRIVATE)]'
	echo '[$(N)] [$(override N)] [$(EXPORTED)]'
	echo "[$$EXPORTED] [$$NOT_EXPORTED]"

test: V += first
test: V_early := $(V)
test: V += $(T)
test: V_early2 := $(V)
test: SIMPLE += a
test: SIMPLE_early := $(SIMPLE)
test: SET = target
test: SET_early := $(SET)
test: SET += more $(T)
test: NEW += a
test: NEW_early := $(NEW)
test: NEW += b
test: NEW_early2 := $(NEW)
# The last assignment decides if it's private.
test: private WAS_PRIVATE = x
test: WAS_PRIVATE += y
test: PRIVATE = x
test: private PRIVATE += y
# And if it's exported.
test: NOT_EXPORTED = x
test: export EXPORTED = x
test: EXPORTED += y
test: export EXPORTED += z
test: $(name_with_modifier) = a literal name

child:
	echo '[$(V)] [$(V_early)] [$(PRIVATE)] [$(WAS_PRIVATE)]'

test: COND = parent
%.x: V = pattern
%.x: V_early := $(V)
%.x: COND ?= pattern
a.x: V_early2 := $(V)
a.x: V += own
a.x: COND += own
%.x:
	echo '$@: [$(V)] [$(V_early)] [$(V_early2)] [$(COND)]'
