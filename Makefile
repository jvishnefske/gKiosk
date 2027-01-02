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

# Generate coverage reports (requires lcov, gcovr and, for the smoke test,
# xvfb-run). The unit tests and taskHelper run directly; gKiosk itself runs
# in smoke_test.sh on a virtual display, so main.cc is measured too.
# Left out of the lcov report: system and Boost headers (already when
# capturing, so that lcov's consistency checks never look at them) ('/usr/*' on Debian
# and Ubuntu, '/nix/*' on NixOS, '*/boost/*'), which are not this project's
# code, and the unit tests themselves ('*_test.cc'), whose failure-reporting
# lines only run when a test fails and would otherwise count against the
# coverage floor.
# coverage-build/sonarqube.xml is the same data in SonarQube's generic
# coverage format, for the SonarCloud scan (sonar.coverageReportPaths). It
# keeps the unit tests: they are SonarCloud sources (its C/C++ analyzer
# ignores sonar.tests), and a source missing from the report counts as
# wholly uncovered there.
# Its branches are the ones in the source: the exception-handling edges gcc
# adds to every call that may throw, and branches gcc marks unreachable,
# are not counted (gcovr --exclude-throw-branches/--exclude-unreachable-branches).
XVFB_RUN ?= xvfb-run -a
GCOVR ?= gcovr

coverage: coverage-build
	@echo "Running coverage build executables..."
	-./coverage-build/taskHelper || true
	./coverage-build/kiosk_logic_test
	./coverage-build/joystick_test
	$(XVFB_RUN) ./smoke_test.sh coverage-build/gKiosk
	@echo "Generating coverage report..."
	lcov --capture --directory coverage-build --output-file coverage-build/coverage.info --ignore-errors source,unused \
		--exclude '/usr/*' --exclude '/nix/*' --exclude '*/boost/*'
	lcov --remove coverage-build/coverage.info '/usr/*' '/nix/*' '*/boost/*' '*_test.cc' --output-file coverage-build/coverage.info --ignore-errors unused
	genhtml coverage-build/coverage.info --output-directory coverage-report
	$(GCOVR) --root . --object-directory coverage-build --exclude-directories 'coverage-build/CMakeFiles/[0-9.]+' \
		--exclude-throw-branches --exclude-unreachable-branches --sonarqube coverage-build/sonarqube.xml --print-summary
	@echo "Coverage report generated in coverage-report/index.html"

# Line coverage floor in percent, checked in CI for the code without a GUI
# (kiosk_logic.cc, joystick.cc/.h and taskHelper.cpp, all fully covered when
# the check was added). Raise it when coverage rises; do not lower it to get
# green. main.cc is measured by the smoke test and sent to SonarCloud, but
# is not part of this figure: it depends on WebKit and the display server.
COVERAGE_FLOOR = 100
COVERAGE_FLOOR_FILES = '*/kiosk_logic.cc' '*/joystick.cc' '*/joystick.h' '*/taskHelper.cpp'

coverage-check:
	lcov --extract coverage-build/coverage.info $(COVERAGE_FLOOR_FILES) --output-file coverage-build/floor.info
	lcov --summary coverage-build/floor.info --fail-under-lines $(COVERAGE_FLOOR)

# Lint (config in .clang-format / .clang-tidy). CI sets CLANG_FORMAT and
# CLANG_TIDY to version-suffixed binaries so that a new LLVM release cannot
# change the result; locally the unsuffixed tools are used.
CLANG_FORMAT ?= clang-format
CLANG_TIDY ?= clang-tidy
LINT_SOURCES = main.cc kiosk_logic.cc kiosk_logic_test.cc joystick.cc joystick_test.cc taskHelper.cpp
LINT_HEADERS = kiosk_logic.h joystick.h

format-check:
	$(CLANG_FORMAT) --dry-run --Werror $(LINT_SOURCES) $(LINT_HEADERS)

tidy: cmake-build/build.ninja
	$(CLANG_TIDY) -p cmake-build $(LINT_SOURCES)

lint: format-check tidy

.PHONY: all test clean coverage coverage-build coverage-check format-check tidy lint
