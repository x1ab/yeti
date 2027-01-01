# Anything can be a variable name if there's an assignment operator after it.
ifeq = a
else := b
endif ?= c
define = d
include += e
override = f
export = g
export define += h
override else += i

test:
	@echo '$(ifeq) $(else) $(endif) $(define) $(include) $(override) $(export)'
