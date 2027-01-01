# Loop variables and function arguments must hide the target's variables with
# the same name, even if they are only referenced by the value of another one.

V = global
via_v = ($(V))
show_args = [$(1)|$(2)]
inner = $(call show_args,inner-$(1))
set_by_name = $(foreach $(1),p q,$(call via_v))

test: V = target
test: 1 = one
test: 2 = two
test: loop = $(foreach V,c d,$(via_v))
test: sub
	echo '$(foreach V,a b,$(V) $(via_v))' after: '$(V)'
	echo '$(loop)' after: '$(via_v)'
	echo '$(call show_args,x)' '$(call show_args,x,y)' '$(call inner,x,y)' after: '$(1) $(2)'
	echo '$(call set_by_name,V)' after: '$(V)'
	echo '$(foreach V,1 2,$(foreach V,$(V)a $(V)b,$(V))$(V))' after: '$(V)'

# The same for the inherited ones.
sub:
	echo '$(foreach V,a b,$(via_v))' after: '$(V)'
	echo '$(call show_args,x)' after: '$(1) $(2)'
