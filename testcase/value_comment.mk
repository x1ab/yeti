# The result of $(value) doesn't include the comment after the value.

A = $(X) a \# b #comment
B := $(value A)#comment
C += c # comment $(
test: D = $(X) d #comment
test: E = e\#f#comment
test: F := $(value D)

test:
	echo '[$(value A)] [$(value B)] [$(value C)] [$(value D)] [$(value E)] [$(value F)]'
