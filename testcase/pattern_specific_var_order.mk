# The matching assignments are applied one by one for each target, in the order
# of the length of their patterns, and then in their original order.

G = global
SIMPLE = simple

test: a.x b.x

a.%: ORDER += a
%.x: ORDER += x
a.%: ORDER += b

# A skipped ?= isn't an earlier value for +=.
%.x: G ?= pattern
%.x: G += extra
%.x: COND ?= first
%.x: COND ?= second
%.x: COND += more

# Appending to a simple variable expands the appended part at once.
%.x: EARLY := early
%.x: EARLY += $(LATE) $(SIMPLE) $@
LATE = late

# A later assignment replaces the earlier ones, even with +=.
%.x: REPLACED += x
a.%: REPLACED = a
%.x: REPLACED += y

%.x: override OVER += override
%.x: OVER = ignored
a.%: SHELL_OUT != echo '$(LATE) $$(SIMPLE)'
a.%: SHELL_OUT += appended

%.x: export EXPORTED = value
a.x: child

show = echo '$@: [$(ORDER)] [$(G)] [$(COND)] [$(EARLY)] [$(REPLACED)] [$(OVER)] [$(SHELL_OUT)] '"[$$EXPORTED]"

%.x:
	$(show)
child:
	$(show)
