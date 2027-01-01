# The automatic variables (and those of the target) must still work in the
# values of a target-specific +=, in both the old and the new part.

CFLAGS = -O2
RECURSIVE = old-$@-$(X)
SIMPLE := simple-$(X)
EMPTY =
EXPANDS_TO_EMPTY = $(EMPTY)
INHERITED = global
X = x

test: a.o b.o parent
	echo done

%.o: CFLAGS += -MMD -MF $*.d
%.o: RECURSIVE += new-$@
%.o: SIMPLE += $(@F) $(X)
%.o: EMPTY += $@
%.o: EXPANDS_TO_EMPTY += $(*F)
%.o: UNDEFINED += $@
%.o: X = target-x
%.o:
	echo '[$(CFLAGS)] [$(RECURSIVE)] [$(SIMPLE)]'
	echo '[$(EMPTY)] [$(EXPANDS_TO_EMPTY)] [$(UNDEFINED)]'
	echo '$(flavor CFLAGS) $(flavor SIMPLE) $(origin CFLAGS)'

# The inherited part must have the values for the child.
parent: child
parent: INHERITED += parent:$@
child: INHERITED += child:$@
parent child:
	echo '$@: [$(INHERITED)]'
