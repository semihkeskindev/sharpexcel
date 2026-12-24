# Shortcuts for working on SharpExcel; CONTRIBUTING.md explains them. All output goes to build/.
#
#   make              build the extension for the PHP on your PATH
#   make test         run all tests: engine, extension and Composer package
#   make format       format the C++ and PHP code
#   make check        fail if something is not formatted
#   make arginfo      regenerate ext/*_arginfo.h after a change to ext/sharpexcel.stub.php
#   make sanitize     run the engine's tests with the address and undefined behavior sanitizers
#   make fuzz         feed damaged files and formulas to the engine for a minute (needs clang++)
#   make clean        delete build/
#
# Another version of PHP:  make test PHP_CONFIG=/usr/bin/php-config8.4
# A single test:           make test-ext TESTS=tests/003_formulas.phpt

PHP_CONFIG ?= php-config
COMPOSER ?= composer
CLANG_FORMAT ?= clang-format
FUZZ_CXX ?= clang++
FUZZ_SECONDS ?= 60
JOBS ?= $(shell getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)

PHP = $(shell $(PHP_CONFIG) --php-binary)
PHP_VERSION = $(shell $(PHP_CONFIG) --version)
PHPIZE = $(subst php-config,phpize,$(PHP_CONFIG))
EXT_BUILD = build/ext-$(PHP_VERSION)
EXTENSION = $(CURDIR)/$(EXT_BUILD)/modules/sharpexcel.so

EXT_SOURCES := $(sort $(wildcard ext/*.cpp ext/lib/src/*/*.cpp))
LIB_SOURCES := $(sort $(wildcard ext/lib/src/*/*.cpp))
FORMATTED := $(filter-out %_arginfo.h,$(wildcard ext/*.cpp ext/*.hpp ext/*.h $(foreach pattern,cpp hpp, \
	ext/lib/*/*.$(pattern) ext/lib/*/*/*.$(pattern))))

.PHONY: ext lib test test-ext test-lib test-package sanitize fuzz format check arginfo clean FORCE

ext: $(EXT_BUILD)/Makefile
	@cp -Rp ext/. $(EXT_BUILD)
	$(MAKE) -C $(EXT_BUILD) -j$(JOBS)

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

test-package: ext vendor/autoload.php
	SHARPEXCEL_SO=$(EXTENSION) $(PHP) -d extension=$(EXTENSION) vendor/bin/phpunit

# Composer runs with the chosen PHP, because the version of PHPUnit depends on it.
vendor/autoload.php: composer.json
	$(PHP) $$(command -v $(COMPOSER)) update --no-interaction --no-progress
	@touch $@

sanitize:
	cmake -S ext/lib -B build/sanitize -DSHARPEXCEL_SANITIZE=ON -DSHARPEXCEL_BUILD_EXAMPLES=OFF
	cmake --build build/sanitize -j$(JOBS)
	cd build/sanitize && ctest --output-on-failure

build/fuzz: $(LIB_SOURCES) ext/lib/tests/fuzz/fuzz.cpp
	@mkdir -p build/corpus
	@echo "Compiling $@"
	@$(FUZZ_CXX) -std=c++17 -g -O1 -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined \
		-Iext/lib/include -Iext/lib/src ext/lib/tests/fuzz/fuzz.cpp $(LIB_SOURCES) -o $@

fuzz: build/fuzz
	build/fuzz -max_total_time=$(FUZZ_SECONDS) -timeout=30 -rss_limit_mb=2048 build/corpus

format: vendor/autoload.php
	@$(CLANG_FORMAT) -i $(FORMATTED)
	vendor/bin/php-cs-fixer fix

check: vendor/autoload.php
	@$(CLANG_FORMAT) --version
	@$(CLANG_FORMAT) --dry-run -Werror $(FORMATTED)
	vendor/bin/php-cs-fixer fix --dry-run --diff

arginfo: $(EXT_BUILD)/Makefile
	@cp -Rp ext/. $(EXT_BUILD)
	$(PHP) $(EXT_BUILD)/build/gen_stub.php -f $(EXT_BUILD)/sharpexcel.stub.php
	cp $(EXT_BUILD)/sharpexcel_arginfo.h $(EXT_BUILD)/sharpexcel_legacy_arginfo.h ext/

clean:
	rm -rf build
