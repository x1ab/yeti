# `\#' is an ordinary character, but inside $(...) it's only replaced in
# assignments and directives (in GNU make 4.2.1).

HASH := \#
$(eval A = a \# b) # = comment \
  B = comment
$(info info \# $(HASH)) # $(
all: B := $(eval C = c \# d) # : comment
D = $(subst x,\#,x) \# \\# comment
define E
$(subst x,\#,x) # not a comment
endef
F = a; b # comment
ifeq ($(subst x,\#,x),$(HASH)) # comment )
G = same
endif # comment

# The lines are joined first.
H = a \
  \
  b # comment
I = $(firstword $(value H))

test: a\#b ; @echo '$^ # $(subst x,\#,x)'
	@echo '[$(A)] [$(B)] [$(C)] [$(D)] [$(F)] [$(G)] [$(H)] [$(I)]'
	@echo '[$(value E)]'
a\#b:
	@echo '$@'
