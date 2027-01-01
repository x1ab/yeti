# An indented line is only a recipe if there's a rule before it, which can
# depend on variables and on the skipped lines.

inactive:
ifeq (a,b)
V = ignored
define V
endef
include ignored
else
	@echo inactive
endif
	@echo after

# The rule is skipped, so the "else" isn't its recipe.
A = before
ifeq (a,b)
unused:
	else
A = selected
endif

# This "else" is the recipe of the rule before the skipped lines.
B = before
in_rule:
ifeq (a,b)
B = ignored
	else
B = ignored
endif

# The assignment can come from a variable.
T = var: C = target
$(T)
	# This is a comment: $(
	ifeq (a,b)
C = ignored
	endif
	D = set

# The recipe can't come from another read.
$(eval in_eval:)
	E = after

# Errors in skipped lines don't matter, and a define hides the rest.
ifeq (a,b)
V := $(
ifeq
else ifeq (
endif
a b c = d
override define V
endif
endef
export else
override endif
else = e
export define = f
V = skipped
endif

ifeq (a,a)
F = first
else ifeq ($(error not evaluated),)
F = second
else
F = third
endif

var:
	@echo '$(A) $(B) $(C) $(D) $(E) $(F) $(V)'

test: inactive in_rule var
