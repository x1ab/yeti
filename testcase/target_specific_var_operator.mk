# Like the modifiers, the operator of a target-specific assignment must be
# literal. It can't come from the variables in the name or the prerequisites.

shell = S!
append = A+
simple = B:
conditional = C?
A = global
prereqs = assigned = value

test: $(shell) = echo ran > marker
test: $(append) = $(X)
test: $(simple) = $(X)
test: $(conditional) = $(X)
test: $(append) += more
X = late

# The value is still expanded only when used.
deferred = test: F = $$(LATE) $$@
$(deferred)
LATE = late

# A variable can have a whole assignment only together with the colon.
whole = test: D := d
$(whole)
E = global
empty = test: E =
$(empty)

test: $(prereqs)
	if test -f marker; then echo ran; else echo safe; fi
	echo '[$(S!)] [$(A)] [$(A+)] [$(B:)] [$(C?)] [$(D)] [$(E)] [$(F)] [$(assigned)]'

assigned = value:
	echo prerequisite '$@'
