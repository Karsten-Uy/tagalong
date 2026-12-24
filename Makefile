# Lets the esp32 commands run from the repo root, for example:
#   make esp32/run
#   make esp32/integration_tests/sine_test
.PHONY: help FORCE

help:
	@"$(MAKE)" --no-print-directory -C esp32 help

esp32/%: FORCE
	@"$(MAKE)" --no-print-directory -C esp32 $*

FORCE:
