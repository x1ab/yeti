# A target's own variables must be applied on those of the matching pattern,
# which are applied on the inherited, and then the global ones.

APPEND = global
APPEND_SIMPLE := global
PATTERN_ONLY = global
UNDER_PATTERN_SET = global
GLOBAL_SET = global

test: a.x b.x c.x

%.x: APPEND += pattern:$@
%.x: APPEND_SIMPLE += pattern:$@
%.x: PATTERN_ONLY += pattern
%.x: UNDER_PATTERN_SET = pattern
%.x: PATTERN_SET = pattern
%.x: PATTERN_COND ?= pattern
%.x: GLOBAL_SET ?= pattern
%.x: REPLACED += pattern

a.x: APPEND += target:$*
a.x: APPEND += target2
a.x: APPEND_SIMPLE += target:$*
a.x: UNDER_PATTERN_SET += target
a.x: PATTERN_SET ?= target
a.x: PATTERN_COND ?= target
a.x: TARGET_SET ?= target
a.x: REPLACED = target

# Simply expanded
b.x: APPEND := b
b.x: PATTERN_SET += b

a.x: GLOBAL_SET ?= target
c.x: SET_BY_PARENT ?= child
c.x: SET_LATER ?= child
c.x: SET_TWICE = first
c.x: SET_TWICE ?= second
SET_LATER = later

test: INHERITED = parent
test: SET_BY_PARENT = parent
c.x: INHERITED += child
%.x: INHERITED += pattern

%.x:
	echo '$@: [$(APPEND)] [$(APPEND_SIMPLE)] [$(PATTERN_ONLY)] [$(UNDER_PATTERN_SET)]'
	echo '$@: [$(PATTERN_SET)] [$(PATTERN_COND)] [$(GLOBAL_SET)] [$(TARGET_SET)] [$(REPLACED)]'
	echo '$@: [$(INHERITED)] [$(SET_BY_PARENT)] [$(SET_LATER)] [$(SET_TWICE)]'
