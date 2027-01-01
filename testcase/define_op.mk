# The `define NAME OP' syntax (GNU make 3.82+).

X := x1

define recursive =
@echo recursive $(X) $@
@echo second line
endef

define simple :=
@echo simple $(X) $@
endef

define posix_simple ::=
@echo posix_simple $(X)
endef

define append
@echo append 1
endef
define append +=

@echo append $(X)
endef

define append_new+=
@echo append_new $(X)
endef

define cond ?=
@echo cond 1
endef
define cond ?=
@echo cond 2
endef

NAME := computed
define $(NAME)_$(subst a=b,c,a=b) = # comment
@echo computed $(X)
endef

override define overridden =
@echo overridden $(X)
endef

define outer =
define inner =
@echo inner $(X)
endef
endef
$(eval $(outer))

define empty =
endef

X := x2

test:
	$(recursive)
	$(simple)
	$(posix_simple)
	$(append)
	$(append_new)
	$(cond)
	$(computed_c)
	$(overridden)
	$(inner)
	@echo "[$(empty)]"
	@echo $(foreach v,recursive simple posix_simple append append_new cond overridden empty,$(origin $v) $(flavor $v))
	@echo $(origin recursive =) $(origin simple :)
