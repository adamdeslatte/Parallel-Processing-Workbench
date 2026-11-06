# Builds and tests the serial, std::thread, MPI, and OpenMP implementations.
# Serial is the source of truth: its output on a generated input is the
# expected result that every other implementation is compared against.
#
#   make              build everything that is ready
#   make test         compare thread, mpi, and openmp against serial
#   make test-thread  compare one implementation (also test-mpi, test-openmp)
#   make run          run everything that is ready on the generated input
#   make run-serial   run one implementation (also run-thread, ...)
#   make clean        remove build/
#
# Settings can be overridden, e.g. make test N=1000000 SEED=7 NP=8
#
# Every implementation reads the same stdin as serial.cpp and prints the same
# two lines: the dot product, then the Monte Carlo estimate. Worker counts:
# thread takes NP as argv[1], openmp gets OMP_NUM_THREADS, mpi gets mpirun -np,
# and only rank 0 may print.
#
# An implementation whose .cpp is empty, or mpi without an MPI compiler, is
# reported as SKIPPED rather than failing.

N    ?= 100000
SEED ?= 42
NP   ?= 4

# Relative, since serial prints 6 significant digits.
DOT_TOL ?= 2e-5
# Absolute. Three standard deviations of the difference between two
# independent 1000-sample estimates of pi.
MC_TOL  ?= 0.22

# Homebrew's GCC 14.2 can't parse the current macOS SDK headers, which use
# _Alignof in C++ mode. SDK_FIX works around that, and passing CXX= drops it.
ifeq ($(origin CXX),default)
CXX := g++-14
SDK_FIX := -D_Alignof=alignof
endif
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
CXXFLAGS += $(SDK_FIX)
MPICXX   ?= mpic++
MPIRUN   ?= mpirun

BUILD    := build
INPUT    := $(BUILD)/input_$(N)_$(SEED).txt
EXPECTED := $(BUILD)/expected_$(N)_$(SEED).txt

IMPLS    := serial thread mpi openmp
PARALLEL := $(filter-out serial,$(IMPLS))

RUN_serial := $(BUILD)/serial
RUN_thread := $(BUILD)/thread $(NP)
RUN_openmp := OMP_NUM_THREADS=$(NP) $(BUILD)/openmp
RUN_mpi    := $(MPIRUN) -np $(NP) $(BUILD)/mpi

EMPTY  := $(foreach p,$(IMPLS),$(if $(shell test -s $(p).cpp && echo y),,$(p)))
NO_MPI := $(if $(and $(shell command -v $(MPICXX)),$(shell command -v $(MPIRUN))),,mpi)
READY  := $(filter-out $(EMPTY) $(NO_MPI),$(IMPLS))

skip_reason = $(if $(filter $(1),$(EMPTY)),not implemented,$(MPICXX) or $(MPIRUN) not found)

READY_TESTS   := $(addprefix test-,$(filter $(READY),$(PARALLEL)))
SKIPPED_TESTS := $(addprefix test-,$(filter-out $(READY),$(PARALLEL)))
READY_RUNS    := $(addprefix run-,$(READY))
SKIPPED_RUNS  := $(addprefix run-,$(filter-out $(READY),$(IMPLS)))

.PHONY: all run test clean $(IMPLS) $(READY_TESTS) $(SKIPPED_TESTS) $(READY_RUNS) $(SKIPPED_RUNS)

all: $(IMPLS)

$(READY): %: $(BUILD)/%

$(filter-out $(READY),$(IMPLS)):
	@echo "SKIP  $@  $(call skip_reason,$@)"

$(BUILD):
	@mkdir -p $@

$(BUILD)/serial: serial.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $< -o $@

$(BUILD)/thread: thread.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -pthread $< -o $@

$(BUILD)/openmp: openmp.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -fopenmp $< -o $@

$(BUILD)/mpi: mpi.cpp | $(BUILD)
	OMPI_CXX=$(CXX) MPICH_CXX=$(CXX) $(MPICXX) $(CXXFLAGS) $< -o $@

$(INPUT): tests/gen_input.sh | $(BUILD)
	tests/gen_input.sh $(N) $(SEED) > $@

$(EXPECTED): $(BUILD)/serial $(INPUT)
	$(RUN_serial) < $(INPUT) > $@

# Each test runs in its own make so one failure doesn't hide the others.
test: $(EXPECTED)
	@status=0; \
	for t in $(addprefix test-,$(PARALLEL)); do \
	  $(MAKE) --no-print-directory $$t || status=1; \
	done; \
	exit $$status

$(READY_TESTS): test-%: $(BUILD)/% $(EXPECTED)
	@$(RUN_$*) < $(INPUT) > $(BUILD)/$*.out || { echo "FAIL  $*  exited with an error"; exit 1; }
	@tests/compare.sh $* $(EXPECTED) $(BUILD)/$*.out $(DOT_TOL) $(MC_TOL)

$(SKIPPED_TESTS):
	@echo "SKIP  $(@:test-%=%)  $(call skip_reason,$(@:test-%=%))"

run: $(addprefix run-,$(IMPLS))

$(READY_RUNS): run-%: $(BUILD)/% $(INPUT)
	@echo "$*:"
	@$(RUN_$*) < $(INPUT)

$(SKIPPED_RUNS):
	@echo "SKIP  $(@:run-%=%)  $(call skip_reason,$(@:run-%=%))"

clean:
	rm -rf $(BUILD)
