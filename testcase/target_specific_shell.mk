# SHELL can also be set for a target. (The tests are run with SHELL=... on the
# command line, so that must be overridden.)

test: normal special
	echo test

special: override SHELL = /bin/echo
special:
	some words

normal:
	echo normal
