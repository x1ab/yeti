# A literal space is invalid in a variable name (see err_var_with_space.mk), but
# an expanded one is OK.

varname_with_ws:=hello, world!
$(varname_with_ws):=PASS

space := $(subst x,,x x)
foo$(space)bar = PASS2
override foo$(space)override := PASS3
$(subst x,foo subst,x) := PASS4

define foo define
PASS5
endef

test:
	echo $(hello, world!)
	echo $(foo bar)
	echo $(foo override)
	echo $(foo subst)
	echo $(foo define)
