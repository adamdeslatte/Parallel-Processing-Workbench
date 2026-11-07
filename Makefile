# Builds and tests the serial, std::thread, MPI, and OpenMP implementations.
# Serial is the source of truth: its output on a generated input is the
# expected result that every other implementation is compared against.
#
# Everything runs in the Docker image, so the whole group gets the same
# toolchain. From the host:
#
#   make                     build everything that is ready
#   make docker-test         compare thread, mpi, and openmp against serial
#   make docker-test-thread  compare one (also docker-test-mpi, docker-test-openmp)
#   make docker-run          run everything that is ready on the generated input
#   make docker-run-serial   run one (also docker-run-thread, ...)
#   make docker-bench        compare running times, see below
#   make docker-shell        open a shell in the container
#   make docker-clean        remove build/
#
# Settings can be overridden, e.g. make docker-test N=1000000 SEED=7 NP=8
#
# Every implementation reads the same stdin as serial.cpp and prints the same
# three lines: the dot product, the Monte Carlo estimate, and the filled array.
# Worker counts:
# thread takes NP as argv[1], openmp gets OMP_NUM_THREADS, mpi gets mpirun -np,
# and only rank 0 may print.
#
# docker-bench runs each implementation REPS times and prints the median time
# of each section, reported through Timer in timing.h. Input parsing isn't
# timed, since it's serial everywhere and would hide any speedup. Use a large
# input, e.g. make docker-bench N=10000000
#
# An implementation whose .cpp is empty is reported as SKIPPED rather than
# failing.

IMPLS    := serial thread mpi openmp
PARALLEL := $(filter-out serial,$(IMPLS))

# The image sets IN_CONTAINER. Inside it, the targets below do the real work.
# On the host, only the docker-* wrappers exist.
ifndef IN_CONTAINER

IMAGE := starving-philosophers

# Runs as the host user so files in build/ aren't owned by root.
DOCKER_RUN := docker run --rm --user $(shell id -u):$(shell id -g) \
              -v "$(CURDIR)":/work -w /work

.DEFAULT_GOAL := docker-all

.PHONY: docker-image docker-shell

docker-image:
	@echo "Checking Docker image (the first build takes a few minutes)..."
	@docker build -q -t $(IMAGE) . > /dev/null

docker-shell: docker-image
	@$(DOCKER_RUN) -it $(IMAGE) bash

docker-%: docker-image
	@$(DOCKER_RUN) $(IMAGE) make $* $(MAKEOVERRIDES)

HOST_BLOCKED := all run test bench clean $(IMPLS) \
                $(addprefix test-,$(PARALLEL)) $(addprefix run-,$(IMPLS))

.PHONY: $(HOST_BLOCKED)

$(HOST_BLOCKED):
	@echo "This runs in Docker so everyone gets the same toolchain: make docker-$@" >&2
	@exit 1

else

N    ?= 100000
SEED ?= 42
NP   ?= 4
REPS ?= 5

# Relative, since serial prints 6 significant digits.
DOT_TOL ?= 2e-5
# Absolute. Three standard deviations of the difference between two
# independent 1000-sample estimates of pi.
MC_TOL  ?= 0.22

CXX      := g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
MPICXX   ?= mpic++
MPIRUN   ?= mpirun

BUILD    := build
INPUT    := $(BUILD)/input_$(N)_$(SEED).txt
EXPECTED := $(BUILD)/expected_$(N)_$(SEED).txt

RUN_serial := $(BUILD)/serial
RUN_thread := $(BUILD)/thread $(NP)
RUN_openmp := OMP_NUM_THREADS=$(NP) $(BUILD)/openmp
RUN_mpi    := $(MPIRUN) -np $(NP) $(BUILD)/mpi

EMPTY  := $(foreach p,$(IMPLS),$(if $(shell test -s $(p).cpp && echo y),,$(p)))
READY  := $(filter-out $(EMPTY),$(IMPLS))

READY_TESTS   := $(addprefix test-,$(filter $(READY),$(PARALLEL)))
SKIPPED_TESTS := $(addprefix test-,$(filter-out $(READY),$(PARALLEL)))
READY_RUNS    := $(addprefix run-,$(READY))
SKIPPED_RUNS  := $(addprefix run-,$(filter-out $(READY),$(IMPLS)))
READY_BENCHES := $(addprefix bench-,$(READY))

.PHONY: all run test bench clean $(IMPLS) $(READY_TESTS) $(SKIPPED_TESTS) \
        $(READY_RUNS) $(SKIPPED_RUNS) $(READY_BENCHES)

all: $(IMPLS)

$(READY): %: $(BUILD)/%

$(filter-out $(READY),$(IMPLS)):
	@echo "SKIP  $@  not implemented"

$(BUILD):
	@mkdir -p $@

$(BUILD)/serial: serial.cpp timing.h | $(BUILD)
	$(CXX) $(CXXFLAGS) $< -o $@

$(BUILD)/thread: thread.cpp timing.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -pthread $< -o $@

$(BUILD)/openmp: openmp.cpp timing.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -fopenmp $< -o $@

$(BUILD)/mpi: mpi.cpp timing.h | $(BUILD)
	$(MPICXX) $(CXXFLAGS) $< -o $@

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
	@echo "SKIP  $(@:test-%=%)  not implemented"

run: $(addprefix run-,$(IMPLS))

$(READY_RUNS): run-%: $(BUILD)/% $(INPUT)
	@echo "$*:"
	@$(RUN_$*) < $(INPUT)

$(SKIPPED_RUNS):
	@echo "SKIP  $(@:run-%=%)  not implemented"

bench: $(READY_BENCHES)
	@tests/bench_report.sh $(BUILD) $(READY)

$(READY_BENCHES): bench-%: $(BUILD)/% $(INPUT)
	@echo "Timing $* ($(REPS) runs)..."
	@for i in $$(seq $(REPS)); do \
	  $(RUN_$*) < $(INPUT) 2>&1 > /dev/null; \
	done | awk '$$1 == "time"' > $(BUILD)/$*.times

clean:
	rm -rf $(BUILD)

endif
