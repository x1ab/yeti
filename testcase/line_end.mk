# Comments and spaces at the end of a line

# These aren't assignments or recipes.
test: first # x = 1
test: second# a := b ; echo wrong
$(nothing) # x = 1
define rule
test: third # y = $(x)
endef
$(eval $(rule))

# The space is a part of the value, also after these.
plain = value # comment
override over = value # comment
override simple := value
export exported = value # comment
override define multi # comment
value
endef

# An escaped one isn't a comment.
escaped = a\#b # c
test: a\#b

test:
	echo '[$(plain)] [$(over)] [$(simple)] [$(exported)] [$(multi)] [$(escaped)]'
	echo "[$$exported]"
	echo '$^'

first second third a\#b:; echo '$@' # = comment
