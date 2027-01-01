# Pattern-specific variables apply to every matching target, no matter which
# rule builds it. The more specific patterns are applied later.

G = global

test: explicit.x both.x st-abc.x dep.x phony double.x sfx.o other.y
test: PARENT = parent

%: ALL = all
st-%.x: V += static
%.x: V += first
%.y: V += y
%.x: V += second
e%.x: V += e
ex%.x: V := ex
both%: V += both
b%.x: V += b
%.x: COND ?= x
both.%: COND ?= both
%.x: G ?= not used
%.x: PARENT ?= pattern
both.x: V += own
dep.x: V += own
phon%: V = phony
%.o: V += suffix
double.%: V += double

show = echo '$@: [$(V)] [$(COND)] [$(G)] [$(PARENT)] [$(ALL)]'

explicit.x:
	$(show)
# Only the last one has a recipe.
both.x: prereq.x
both.x:
	$(show)
# The recipe comes from the pattern, but there's another rule, too.
dep.x: prereq.x
%.x:
	$(show)
st-abc.x: st-%.x:
	$(show)
phony:
	$(show)
.PHONY: phony
double.x::
	$(show)
double.x::
	$(show) again
.c.o:
	$(show)
sfx.c:
	touch $@
other.y:
	$(show)
