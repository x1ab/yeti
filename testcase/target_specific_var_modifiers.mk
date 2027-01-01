# override, export and private in target-specific assignments.

INHERITABLE = global
PRIVATE = global
APPENDED = global
BOTH = global
export GLOBAL_EXPORT = global

test: sub1 other
test: override INHERITABLE = test
test: private PRIVATE = test
test: private APPENDED += test
test: override export BOTH := test $(PRIVATE)
test: export EXPORTED = it's "$@" $$ \ `x` #comment
test: export EXPORTED_APPEND += a
test: export EXPORTED_APPEND += b
test: GLOBAL_EXPORT = test
test: override = not a modifier
test: export = me neither
test:
	echo '$@: [$(INHERITABLE)] [$(PRIVATE)] [$(APPENDED)] [$(BOTH)]'
	echo "$@: [$$EXPORTED] [$$EXPORTED_APPEND] [$$GLOBAL_EXPORT] [$$BOTH] [$$INHERITABLE]"
	echo '$@: [$(override)] [$(export)] $(origin INHERITABLE) $(origin PRIVATE)'
	@echo "again: [$$EXPORTED_APPEND]"; \
	echo "continued: [$$EXPORTED_APPEND]"

sub1: private PRIVATE = sub1
sub1: APPENDED += sub1
sub1: sub2
sub1 sub2:
	echo '$@: [$(INHERITABLE)] [$(PRIVATE)] [$(APPENDED)] [$(BOTH)]'
	echo "$@: [$$EXPORTED_APPEND] [$$GLOBAL_EXPORT] [$$BOTH] [$$INHERITABLE]"

other:
	true
