GUPPY ?= guppy

.PHONY: all test clean

all: test

test: clean
	$(GUPPY) iso-test1.script
	$(GUPPY) test2.script
	@echo ISO regression PASS
	@echo Log: iso-regression.log

clean:
	-@rm -f iso-regression.log

PYTHON ?= python3
.PHONY: generated
generated:
	$(PYTHON) test-iso-tree.py "$(GUPPY)"
	$(PYTHON) test-iso-fail.py "$(GUPPY)"
	$(PYTHON) test-iso-time.py "$(GUPPY)"
	$(PYTHON) test-iso-chain.py "$(GUPPY)"
