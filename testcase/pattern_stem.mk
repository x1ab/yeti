# The stem can't be empty in implicit rules and pattern-specific variables, but
# it can be in functions and static pattern rules. The prefix and the suffix of
# the pattern can never overlap.

ab%bc: V = hit
lib%.a: V = lib

test: abc abbc abXbc lib.a libx.a static.a stem-stem functions

abc abbc abXbc lib.a libx.a:
	@echo '$@ [$(V)]'

# Only the last one can build it.
stem%-stem:
	@echo 'wrong rule'
stem-%:
	@echo '$@ from $*'

static.a: static%.a:
	@echo '$@ from $*'

LIST = abc abbc abXbc
functions:
	@echo '$(filter ab%bc,$(LIST)) | $(filter-out ab%bc,$(LIST))'
	@echo '$(patsubst ab%bc,<%>,$(LIST)) | $(LIST:ab%bc=<%>)'
