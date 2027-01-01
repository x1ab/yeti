# `::=' is the same as `:=' (GNU make 4.0+).

X := 1

plain ::= $(X) a::=b c=d
nospace::=$(X)
empty ::=
$(subst x,computed,x)_name ::= $(X)
override overridden ::= $(X)
export exported ::= $(X) not_exported
not_exported := FAIL

X := 2

test: specific ::= $(X)
test: specific_nospace::=$(X)
pattern_%: pattern ::= $(X)

X := 3

test: pattern_x double_colon
	@echo "[$(plain)] [$(nospace)] [$(empty)] [$(computed_name)] [$(overridden)]"
	@echo "[$(specific)] [$(specific_nospace)]"
	@echo "[$$exported] [$$not_exported]"
	@echo $(foreach v,plain nospace empty computed_name overridden exported specific,$(flavor $v))

pattern_%:
	@echo "[$(pattern)]"

# Still a rule:
double_colon:: ; @echo $@ 1
double_colon::; @echo $@ 2
