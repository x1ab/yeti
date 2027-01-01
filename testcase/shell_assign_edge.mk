# A single dollar at the end is literal, and an empty command isn't run.

dollar != printf '$$'
price != printf '5$$'
DOLLAR := a$
ONE = 1$
failed != exit 7
empty !=
blank != $(none) $(none)
STATUS := $(.SHELLSTATUS) $(shell exit 3)$(shell )$(.SHELLSTATUS)

test:
	echo '[$(dollar)] [$(value dollar)] [$(price)] [$(DOLLAR)] [$(ONE)] [$(empty)$(blank)] [$(STATUS)]'
	echo a$
