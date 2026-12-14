# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
# Optional macOS convenience wrapper; ./dev requires no host Make installation.
.DEFAULT_GOAL := build
.PHONY: setup setup-builder setup-tester build test test-rom screenshot check versions shell package clean
setup setup-builder setup-tester build test test-rom screenshot check versions shell package clean:
	./dev $@
