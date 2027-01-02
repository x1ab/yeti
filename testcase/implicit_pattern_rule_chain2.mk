# foo.y is made by another implicit rule.

test1:
	touch foo.x

test2: foo.z

%.z: %.y
	cp $< $@

%.y: %.x
	cp $< $@

# Mentioned only to stop GNU make deleting it as an intermediate file.
keep: foo.y
