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

# A rule that was in use in a failed chain can still be used in another:
test9: i.try

# What was found for a failed candidate doesn't affect later targets:
test10: j.cand j.alt

# A suffix rule without a recipe can't make intermediate files:
test11: k.sfx

# A rule that would need an empty stem doesn't count as more specific than `%':
test12: l

KEEP: d/a.o b.o b.c c.mid2 f.mid2 g.o h.o

d/a.cpp g.cpp h.cpp b.y c.mid1 f.src2 e.src.zip.unzip x.grow.grow.grow aai.src3 j.src4 k.el l.any1:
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

%.try: a%.step
	echo try1 $@ from $<
%.try: %.step
	echo try2 $@ from $<
%.step: a%.step
	echo step $@ from $<
aa%.step: aa%.src3
	echo first step $@ from $<

$(shell touch j.cand)
%.cand: %.alt %.missing
	echo FAIL
%.alt: %.mid4
	echo FAIL
%.mid4: %.src4
	echo FAIL
%.alt: %.cand
	echo alt $@ from $<

%.sfx: %.elc
	echo FAIL
.el.elc:

l%: l%.nope
	echo FAIL
%: %.any2
	echo any $@ from $<
%.any2: %.any1
	echo any2 $@ from $<
