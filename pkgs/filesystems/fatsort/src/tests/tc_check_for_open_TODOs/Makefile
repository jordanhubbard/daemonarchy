include ../testconfig.mk

all: passed

passed: 
	! grep "TODO" ../../src/*.[hc] ../../CHANGES.md
	touch passed

clean:
	rm -f passed

.PHONY: clean

