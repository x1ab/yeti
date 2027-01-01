# The command runs once, when the assignment is read, but `$' in its output is
# only expanded when the variable is used. The `!' must not get into the name.

X = early
basic != echo hello
no_space!=echo hello
lines != printf 'a\nb\n'
arg != echo '$(X)'
expanded_later != echo '$$(X)'
special != echo 'a \# b = c : d'
empty != true
empty != echo no longer
override overridden != echo override
overridden = makefile
export exported != echo in the environment
appended != echo '$$(X)'
appended += more
replaced := old
replaced != echo new
runs != echo run >> runs.txt; wc -l < runs.txt
define multiline !=
echo one;
echo two
endef
X = late

%.x: pattern != echo '$$@ $$(X)'
test: target != echo '$$@ $$(X)'
test: override target_override != echo '$(X)'
test: a.x
	echo '[$(basic)] [$(no_space)] [$(lines)] [$(arg)] [$(expanded_later)]'
	echo '[$(special)] [$(empty)] [$(overridden)] [$(appended)] [$(replaced)]'
	echo '[$(multiline)] [$(target)] [$(target_override)]'
	echo '[$(strip $(runs))] [$(strip $(runs))]'
	echo "[$$exported]"
	echo '$(flavor basic) $(origin basic) $(origin overridden) [$(value expanded_later)]'
	echo '$(origin basic !) $(origin no_space!)'

a.x: own != echo own
%.x:
	echo '[$(pattern)] [$(own)]'
