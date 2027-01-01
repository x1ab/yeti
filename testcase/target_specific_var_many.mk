# Enough variables to make the hash tables grow. (An invalid iterator used
# there is only noticed in a build with -D_GLIBCXX_DEBUG.)
NUMBERS = 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25

$(foreach n,$(NUMBERS),$(eval V$(n) = global))
$(foreach n,$(NUMBERS),$(eval test: V$(n) = test$(n)))
$(foreach n,$(NUMBERS),$(eval a: V$(n) += a$(n)))

test: a b
	echo $(foreach n,$(NUMBERS),$(V$(n)))

a b:
	echo $(foreach n,$(NUMBERS),$(V$(n)))
