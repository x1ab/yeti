# Later assignments of the same target-specific variable, and the global one.

A = global
B = global
C = global
D = global

# The value of the `override' stays, but the last assignment decides whether
# that's appended to the global one.
test: override A += override
test: A = ignored
test: A_READ := $(A)

test: override B += override
test: B += ignored
test: B_READ := $(B)

# A ?= only changes the modifiers of an existing value.
test: private C = test
test: C ?= ignored
test: private D = test

# The recipe can still change the global value.
E = global
test: E += test
test: F = $(E)

test: child
	$(eval E = changed)echo '[$(A)] [$(A_READ)] [$(B)] [$(B_READ)] [$(C)] [$(E)] [$(F)]'

child:
	echo '[$(C)] [$(D)]'
