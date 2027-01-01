# Chains of implicit rules. (KEEP stops GNU make deleting the intermediate files,
# by mentioning them, which kati never does.)

test1: d/a.exe

# Longer chain, with a suffix rule:
test2: b.exe

# The rule for the existing file is preferred, even if it's not the last one:
test3: c.out

# A rule can't be used twice in a chain (so there's no infinite recursion):
test4: x.grow

# Match-anything rules can't make intermediate files:
test5: e.any

# Falls back to another chain if the first choice can't be completed:
test6: f.out

# A target with no recipe (prerequisites only) can also be chained:
test7: g.exe
g.exe: g.extra

# With an order-only prerequisite:
test8: h.exe

KEEP: d/a.o b.o b.c c.mid2 f.mid2 g.o h.o

d/a.cpp g.cpp h.cpp b.y c.mid1 f.src2 e.src:
	mkdir -p $(dir $@)
	echo $@ > $@
g.extra:
	touch $@
stamp:
	@touch $@

%.exe: %.o
	echo link $@ from $<
	cp $< $@
%.o: %.cpp | stamp
	echo c++ $@ from $< stem $*
	cp $< $@
%.o: %.c
	echo cc $@ from $<
	cp $< $@
.y.c:
	echo yacc $@ from $<
	cp $< $@

%.out: %.mid1
	echo out1 $@ from $<
	cp $< $@
%.out: %.mid2
	echo out2 $@ from $<
	cp $< $@
%.mid1: %.src1
	echo mid1 $@ from $<
	cp $< $@
%.mid2: %.src2
	echo mid2 $@ from $<
	cp $< $@

%.grow: %.grow.grow
	cp $< $@

%.any: %.src.zip
	cp $< $@
%: %.unzip
	cp $< $@
