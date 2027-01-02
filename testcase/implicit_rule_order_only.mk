# The order-only prerequisites also matter when choosing an implicit rule.

# The specific rule would need a chain for x.chain, so the other one is better:
test1: ax.chained

# The same inside a chain:
test2: ay.parent

# Nothing can make z.missing:
test3: az.unmakeable

# The specific rule is used if it doesn't need a chain, or there's nothing else:
test4: au.chained
test5: av.only

%.chained: %.src
	@echo '$@: fallback from $<'
a%.chained: %.src | %.chain
	@echo '$@: specific from $<'
%.parent: %.chained
	@echo '$@ from $<'

%.unmakeable: %.src
	@echo '$@: fallback from $<'
a%.unmakeable: %.src | %.missing
	@echo '$@: specific from $<'

a%.only: %.src | %.chain
	@echo '$@: specific from $<'

%.chain: %.src
	@echo '$@ from $<'
u.chain:
	@echo '$@'

ax.src x.src ay.src y.src az.src z.src au.src u.src v.src:
	@true
