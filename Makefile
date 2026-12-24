# Shortcuts for working on SharpExcel; CONTRIBUTING.md explains them. All output goes to build/.
#
#   make              build the extension for the PHP on your PATH
#   make test         run all tests: engine, extension and Composer package
#   make coverage     the same, and report the lines that no test reaches (needs gcovr and the PHP extension pcov)
#   make test-original  run tests/Compatibility with PHPExcel 1.8.2 itself (needs PHP 7.4)
#   make format       format the C++ and PHP code
#   make check        fail if something is not formatted
#   make arginfo      regenerate ext/*_arginfo.h after a change to ext/sharpexcel.stub.php
#   make sanitize     run the engine's tests with the address and undefined behavior sanitizers
#   make fuzz         feed damaged files and formulas to the engine for a minute (needs clang++)
#   make fuzz-package  feed random documents to the readers written in PHP and random values to all methods
#   make clean        delete build/
#
# Another version of PHP:  make test PHP_CONFIG=/usr/bin/php-config8.4
# A single test:           make test-ext TESTS=tests/003_formulas.phpt
#                          make test-package TESTS=tests/SecurityTest.php

PHP_CONFIG ?= php-config
COMPOSER ?= composer
CLANG_FORMAT ?= clang-format
FUZZ_CXX ?= clang++
FUZZ_SECONDS ?= 60
FUZZ_SEED ?= 1
JOBS ?= $(shell getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
# "make coverage" fails below this percentage of the lines, separately for the engine, the extension and the PHP classes.
COVERAGE_MINIMUM ?= 98
GCOVR ?= gcovr

PHP = $(shell $(PHP_CONFIG) --php-binary)
PHP_VERSION = $(shell $(PHP_CONFIG) --version)
PHPIZE = $(subst php-config,phpize,$(PHP_CONFIG))
EXT_BUILD = build/ext-$(PHP_VERSION)
EXTENSION = $(CURDIR)/$(EXT_BUILD)/modules/sharpexcel.so
# PHPUnit and what else belongs to the chosen version of PHP
VENDOR = vendor/.php-$(PHP_VERSION)

EXT_SOURCES := $(sort $(wildcard ext/*.cpp ext/lib/src/*/*.cpp))
FORMATTED := $(filter-out %_arginfo.h,$(wildcard ext/*.cpp ext/*.hpp ext/*.h $(foreach pattern,cpp hpp, \
	ext/lib/*/*.$(pattern) ext/lib/*/*/*.$(pattern))))

.PHONY: ext lib test test-ext test-lib test-package test-original coverage sanitize fuzz fuzz-package format check arginfo clean FORCE

ext: $(EXT_BUILD)/Makefile
	@cp -Rp ext/. $(EXT_BUILD)
	@$(call forget_objects,$(EXT_BUILD))
	$(MAKE) -C $(EXT_BUILD) -j$(JOBS)

# The makefiles of older versions of PHP do not know which files include a header (there are no .dep files), so
# everything is compiled again when a header has changed.
forget_objects = if test -f $(1)/modules/sharpexcel.so && test -z "$$(find $(1) -name '*.dep' | head -1)" && \
	test -n "$$(find ext -name '*.h*' -newer $(1)/modules/sharpexcel.so | head -1)"; then $(MAKE) -C $(1) clean; fi

# "configure" lists the source files, so it runs again when one is added or removed.
$(EXT_BUILD)/.sources: FORCE
	@mkdir -p $(EXT_BUILD)
	@echo $(EXT_SOURCES) | cmp -s - $@ || echo $(EXT_SOURCES) > $@

$(EXT_BUILD)/Makefile: ext/config.m4 $(EXT_BUILD)/.sources
	@cp -Rp ext/. $(EXT_BUILD)
	cd $(EXT_BUILD) && $(PHPIZE) && ./configure --with-php-config=$(PHP_CONFIG)

lib:
	cmake -S ext/lib -B build/lib
	cmake --build build/lib -j$(JOBS)

test: test-lib test-ext test-package

test-lib: lib
	cd build/lib && ctest --output-on-failure

test-ext: ext
	cd $(EXT_BUILD) && rm -f tests/*.diff && NO_INTERACTION=1 REPORT_EXIT_STATUS=1 $(MAKE) test || \
		{ for file in tests/*.diff; do echo "--- $$file"; cat "$$file"; done; false; }

test-package: ext $(VENDOR)
	SHARPEXCEL_SO=$(EXTENSION) $(PHP) -d extension=$(EXTENSION) vendor/bin/phpunit $(TESTS)

test-original: build/phpexcel $(VENDOR)
	$(PHP) -d memory_limit=1G vendor/bin/phpunit --bootstrap tests/original.php tests/Compatibility

build/phpexcel:
	$(COMPOSER) create-project phpoffice/phpexcel $@ 1.8.2 --ignore-platform-reqs --no-install --no-interaction --no-progress

# Composer runs with the chosen PHP, because the version of PHPUnit depends on it.
$(VENDOR): composer.json
	$(PHP) $$(command -v $(COMPOSER)) update --no-interaction --no-progress
	@rm -f vendor/.php-*
	@touch $@

# The engine is measured with its own tests, the extension and the PHP classes with those that run in PHP.
COVERAGE = build/coverage
GCOVR_OPTIONS = --gcov-ignore-errors=no_working_dir_found --exclude-throw-branches --exclude-unreachable-branches \
	--exclude-noncode-lines --fail-under-line $(COVERAGE_MINIMUM)

coverage: $(VENDOR)
	cmake -S ext/lib -B $(COVERAGE)/lib -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="--coverage -O0" -DSHARPEXCEL_BUILD_EXAMPLES=OFF
	cmake --build $(COVERAGE)/lib -j$(JOBS)
	@mkdir -p $(COVERAGE)/ext
	@cp -Rp ext/. $(COVERAGE)/ext
	test -f $(COVERAGE)/ext/Makefile || { cd $(COVERAGE)/ext && $(PHPIZE) && \
		CXXFLAGS="--coverage -O0" LDFLAGS=--coverage ./configure --with-php-config=$(PHP_CONFIG); }
	@$(call forget_objects,$(COVERAGE)/ext)
	$(MAKE) -C $(COVERAGE)/ext -j$(JOBS)
	find $(COVERAGE) -name '*.gcda' -delete
	cd $(COVERAGE)/lib && ctest --output-on-failure
	cd $(COVERAGE)/ext && NO_INTERACTION=1 REPORT_EXIT_STATUS=1 $(MAKE) test
	SHARPEXCEL_SO=$(CURDIR)/$(COVERAGE)/ext/modules/sharpexcel.so $(PHP) -d extension=$(CURDIR)/$(COVERAGE)/ext/modules/sharpexcel.so \
		-d pcov.directory=$(CURDIR) -d memory_limit=1G vendor/bin/phpunit --coverage-filter src --coverage-clover $(COVERAGE)/php.xml
	@echo "--- Engine"
	$(GCOVR) -r ext/lib --filter ext/lib/src/ --filter ext/lib/include/ $(GCOVR_OPTIONS) $(COVERAGE)/lib
	@echo "--- Extension"
	$(GCOVR) -r $(COVERAGE)/ext --filter '$(COVERAGE)/ext/[a-z]+\.(cpp|hpp|h)$$' $(GCOVR_OPTIONS) $(COVERAGE)/ext
	@echo "--- PHP classes"
	$(PHP) tests/coverage.php $(COVERAGE)/php.xml $(COVERAGE_MINIMUM)

sanitize:
	cmake -S ext/lib -B build/sanitize -DSHARPEXCEL_SANITIZE=ON -DSHARPEXCEL_BUILD_EXAMPLES=OFF
	cmake --build build/sanitize -j$(JOBS)
	cd build/sanitize && ctest --output-on-failure

fuzz:
	CXX=$(FUZZ_CXX) cmake -S ext/lib -B build/fuzz -DSHARPEXCEL_FUZZ=ON
	cmake --build build/fuzz -j$(JOBS)
	@mkdir -p build/corpus
	build/fuzz/sharpexcel_fuzz -max_total_time=$(FUZZ_SECONDS) -timeout=30 -rss_limit_mb=2048 build/corpus

fuzz-package: ext
	$(PHP) -d memory_limit=1G -d extension=$(EXTENSION) tests/fuzz.php $(FUZZ_SECONDS) $(FUZZ_SEED)

format: $(VENDOR)
	@$(CLANG_FORMAT) -i $(FORMATTED)
	vendor/bin/php-cs-fixer fix

check: $(VENDOR)
	@$(CLANG_FORMAT) --version
	@$(CLANG_FORMAT) --dry-run -Werror $(FORMATTED)
	vendor/bin/php-cs-fixer fix --dry-run --diff

arginfo: $(EXT_BUILD)/Makefile
	@cp -Rp ext/. $(EXT_BUILD)
	$(PHP) $(EXT_BUILD)/build/gen_stub.php -f $(EXT_BUILD)/sharpexcel.stub.php
	cp $(EXT_BUILD)/sharpexcel_arginfo.h $(EXT_BUILD)/sharpexcel_legacy_arginfo.h ext/

clean:
	rm -rf build
