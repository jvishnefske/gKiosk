all: cmake-build/build.ninja
	cmake --build cmake-build

cmake-build/build.ninja:
	cmake -B cmake-build -S . -GNinja

test: all
	ctest --test-dir cmake-build --output-on-failure

clean:
	rm -rf cmake-build coverage-build coverage-report

# Coverage build with gcov instrumentation
coverage-build/build.ninja:
	cmake -B coverage-build -S . -GNinja \
		-DCMAKE_CXX_FLAGS="--coverage -fprofile-arcs -ftest-coverage -g -O0" \
		-DCMAKE_C_FLAGS="--coverage -fprofile-arcs -ftest-coverage -g -O0" \
		-DCMAKE_EXE_LINKER_FLAGS="--coverage"

coverage-build: coverage-build/build.ninja
	cmake --build coverage-build

# Generate coverage report (requires lcov).
# Removed from the report: system and Boost headers ('/usr/*' on Debian and
# Ubuntu, '/nix/*' on NixOS, '*/boost/*'), which are not this project's
# code, and the unit tests themselves ('*_test.cc'), whose failure-reporting
# lines only run when a test fails and would otherwise count as uncovered.
coverage: coverage-build
	@echo "Running coverage build executables..."
	-./coverage-build/taskHelper || true
	./coverage-build/kiosk_logic_test
	@echo "Generating coverage report..."
	lcov --capture --directory coverage-build --output-file coverage-build/coverage.info --ignore-errors source
	lcov --remove coverage-build/coverage.info '/usr/*' '/nix/*' '*/boost/*' '*_test.cc' --output-file coverage-build/coverage.info --ignore-errors unused
	genhtml coverage-build/coverage.info --output-directory coverage-report
	@echo "Coverage report generated in coverage-report/index.html"

# Line coverage floor in percent, checked in CI. It is the level measured
# when the check was added (kiosk_logic.cc and taskHelper.cpp, both fully
# covered). Raise it when coverage rises; do not lower it to get green.
# main.cc is not part of the figure: it needs a display and is never run by
# the coverage build, so lcov has no data for it.
COVERAGE_FLOOR = 100

coverage-check:
	lcov --summary coverage-build/coverage.info --fail-under-lines $(COVERAGE_FLOOR)

# Lint (config in .clang-format / .clang-tidy). CI sets CLANG_FORMAT and
# CLANG_TIDY to version-suffixed binaries so that a new LLVM release cannot
# change the result; locally the unsuffixed tools are used.
CLANG_FORMAT ?= clang-format
CLANG_TIDY ?= clang-tidy
LINT_SOURCES = main.cc kiosk_logic.cc kiosk_logic_test.cc taskHelper.cpp
LINT_HEADERS = kiosk_logic.h

format-check:
	$(CLANG_FORMAT) --dry-run --Werror $(LINT_SOURCES) $(LINT_HEADERS)

tidy: cmake-build/build.ninja
	$(CLANG_TIDY) -p cmake-build $(LINT_SOURCES)

lint: format-check tidy

.PHONY: all test clean coverage coverage-build coverage-check format-check tidy lint
