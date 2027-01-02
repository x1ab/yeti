# The order of preference between implicit rules that can all be used.

test: a.first a.replaced a.moved a.removed a.ordered a.multi a.long.stem ab.stem \
	a.x.two a.norecipe a.empty

a.src1 a.src2 a.long.src1 a.x.src1 ab.src1 b.src1:
	@true

# The first one wins,
%.first: %.src1
	@echo '$@ from $<'
%.first: %.src2
	@echo '$@ from $<, wrong'

# except if a later one replaces it, with the same prerequisites.
%.replaced: %.src1
	@echo '$@ from $<, wrong'
%.replaced: %.src1
	@echo '$@ from $<'

# The replacement counts as a new rule.
%.moved: %.src1
	@echo '$@ from $<, wrong'
%.moved: %.src2
	@echo '$@ from $<'
%.moved: %.src1
	@echo '$@ from $<, wrong'

# Without a recipe, it only removes the old one.
%.removed: %.src1
	@echo '$@ from $<, wrong'
%.removed: %.src2
	@echo '$@ from $<'
%.removed: %.src1

# It's also a replacement if only the kind of the prerequisites is different,
# but not if their order is.
%.ordered: %.src1 %.src2
	@echo '$@ from $^, wrong'
%.ordered: %.src1 | %.src2
	@echo '$@ from $^'
%.ordered: %.src2 %.src1
	@echo '$@ from $^, wrong'

# A rule with more targets can't be replaced.
%.multi %.multi2: %.src1
	@echo '$@ from $<'
%.multi: %.src1
	@echo '$@ from $<, wrong'

# The shortest stem wins, in any order, with either a longer suffix or prefix.
%.stem: %.src1
	@echo '$@ from $<, wrong'
%.long.stem: %.src1
	@echo '$@ from $<, stem $*'
a%.stem: %.src1
	@echo '$@ from $<, stem $*'

# It's about the matching target of the rule, not the first one.
%.two %.x.two: %.src1
	@echo '$@ from $<, stem $*'
%.two: %.x.src1
	@echo '$@ from $<, wrong'

# Rules without a recipe can't be used for anything,
%.norecipe: %.src1
%.norecipe: %.src2
	@echo '$@ from $<'
# but an empty recipe is also a recipe.
%.empty: %.src1 ;
%.empty: %.src2
	@echo '$@ from $<, wrong'
