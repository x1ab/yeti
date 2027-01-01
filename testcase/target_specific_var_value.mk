# The original text of target-specific variables must be available, too.

GLOBAL = global $(X)
X = x

test: REC = $(X) $@ $$
test: SIMPLE := $(X) $$
test: GLOBAL += more $(X)
test: FROM_X = a$(X)b
test: EMPTY =
test: X = y
test:
	echo '[$(value REC)] [$(value SIMPLE)] [$(value GLOBAL)] [$(value FROM_X)] [$(value EMPTY)]'
	echo '[$(REC)] [$(SIMPLE)] [$(GLOBAL)] [$(FROM_X)] [$(EMPTY)]'
