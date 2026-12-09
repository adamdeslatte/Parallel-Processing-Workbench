# Builds and tests the program in src/, which runs the LOOP, DOT, and PI
# workloads sequentially or with std::thread, OpenMP, or MPI, as chosen by a
# config on stdin.
#
# Everything runs in the Docker image, so the whole group gets the same
# toolchain. From the host:
#
#   make                    build the program
#   make docker-run         run it, see below
#   make docker-input       type a config, press Ctrl-D, and run it
#   make docker-test        run every case in tests/cases
#   make docker-shell       open a shell in the container
#   make docker-clean       remove build/
#   make docker-race        run the race condition demo in src/race.cpp
#   make docker-all-models  run every workload in every model, then summarize
#   make docker-trace       show TRACE mode for each model on a small input
#   make docker-small       docker-all-models on a tiny input, where sequential wins
#   make docker-loop        run LOOP in every model, then summarize
#   make docker-dot         the same for DOT
#   make docker-pi          the same for PI
#
# docker-run builds a config from defaults (DOT, SEQUENTIAL, SIZE 1000000),
# and any config field set on the command line replaces its default.
# CONFIG=FILE starts from a file instead, and fields still override it:
#
#   make docker-run MODE=OPENMP WORKLOAD=PI THREADS=8
#   make docker-run MODE=STD_THREAD SCHEDULE=DYNAMIC CHUNK=500
#   make docker-run CONFIG=tests/cases/invalid_size_letters.txt
#   make docker-run CONFIG=tests/cases/sched_openmp_static.txt SIZE=10000000
#
# The config that ran is saved as build/run.txt. tests/launch.sh starts the
# program under mpirun when the mode needs MPI, with PROCESSES ranks. NP=n
# launches n ranks for any mode instead, and NP=0 runs without mpirun, e.g. to
# test a mismatched or missing launcher:
#
#   make docker-run MODE=MPI PROCESSES=4 NP=2
#
# docker-all-models runs LOOP, DOT, then PI, each in SEQUENTIAL, STD_THREAD,
# OPENMP, and MPI. It takes the same fields and CONFIG as docker-run, except
# that it sets WORKLOAD and MODE itself:
#
#   make docker-all-models SIZE=10000000 SCHEDULE=DYNAMIC
#
# docker-loop, docker-dot, and docker-pi do the same for one workload:
#
#   make docker-dot THREADS=8 PROCESSES=8
#
# docker-small is docker-all-models with SIZE 100 and REPETITIONS 10, small
# enough that starting threads and messaging ranks costs more than the work,
# so sequential is fastest. Fields override those defaults:
#
#   make docker-small SIZE=10 THREADS=8
#
# docker-trace traces STD_THREAD, OPENMP, and MPI on a DOT of SIZE 20 with
# 3 workers and CYCLIC chunks of 4. MODEL picks one model, and the other
# fields and CONFIG work as in docker-run:
#
#   make docker-trace MODEL=MPI SCHEDULE=DYNAMIC
#
# docker-race takes SIZE, THREADS, and SEED (defaults 100000, 4, 42):
#
#   make docker-race THREADS=8 SIZE=1000000
#
# Each test case is tests/cases/NAME.txt, a config, and NAME.expect, lines
# that must all appear in the output. An optional NAME.np holds an NP value.
# A race_NAME.txt holds the race demo's SIZE THREADS SEED instead of a config.
# tests/README.md says what each case verifies.

# The image sets IN_CONTAINER. Inside it, the targets below do the real work.
# On the host, only the docker-* wrappers exist.
ifndef IN_CONTAINER

IMAGE := starving-philosophers

# Runs as the host user so files in build/ aren't owned by root.
DOCKER_RUN := docker run --rm --user $(shell id -u):$(shell id -g) \
              -v "$(CURDIR)":/work -w /work

.DEFAULT_GOAL := docker-all

# A terminal when stdin is the keyboard, so typing works. Piped input, as in
# make docker-input < config.txt, gets plain -i instead.
TTY := $(shell [ -t 0 ] && echo t)

.PHONY: docker-image docker-shell docker-input

docker-image:
	@echo "Checking Docker image (the first build takes a few minutes)..."
	@docker build -q -t $(IMAGE) . > /dev/null

docker-shell: docker-image
	@$(DOCKER_RUN) -it $(IMAGE) bash

docker-input: docker-image
	@$(DOCKER_RUN) -i$(TTY) $(IMAGE) make input

docker-%: docker-image
	@$(DOCKER_RUN) $(IMAGE) make $* $(MAKEOVERRIDES)

HOST_BLOCKED := all run input test clean race all-models trace small loop dot pi

.PHONY: $(HOST_BLOCKED)

$(HOST_BLOCKED):
	@echo "This runs in Docker so everyone gets the same toolchain: make docker-$@" >&2
	@exit 1

else

CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
MPICXX   ?= mpic++

# Leaves out Open MPI's deprecated C++ bindings, whose headers trip -Wextra.
# The C API that mpi.h provides is unaffected.
MPIFLAGS := -DOMPI_SKIP_MPICXX

# Seconds before a test case counts as hung, e.g. ranks that disagree on an
# error path and wait on each other forever.
TIMEOUT ?= 60

BUILD := build
PROG  := $(BUILD)/prog
SRCS  := $(wildcard src/*.cpp)
HDRS  := $(wildcard src/*.h)
CASES := $(wildcard tests/cases/*.txt)

RACE      := $(BUILD)/race
RACE_SRCS := src/race.cpp src/sequential.cpp

# Config fields that can be set on the command line. Only command-line values
# count, so environment variables with the same names are ignored.
FIELDS   := WORKLOAD MODE MODEL SIZE THREADS PROCESSES SCHEDULE CHUNK SEED REPETITIONS
SETTINGS := $(foreach f,$(FIELDS),$(if $(filter command line,$(origin $(f))),$(f)=$($(f))))

.PHONY: all run input test clean race all-models trace small loop dot pi

all: $(PROG)

$(BUILD):
	@mkdir -p $@

$(PROG): $(SRCS) $(HDRS) | $(BUILD)
ifeq ($(SRCS),)
	@echo "No source files in src/ yet" >&2
	@exit 1
else
	$(MPICXX) $(CXXFLAGS) $(MPIFLAGS) -fopenmp -pthread $(SRCS) -o $@
endif

run: $(PROG)
	@tests/make_config.sh $(if $(CONFIG),--base $(CONFIG)) $(SETTINGS) > $(BUILD)/run.txt
	@tests/launch.sh $(BUILD)/run.txt

# Runs every workload in every model with the same config, keeping going
# after a failure and exiting nonzero at the end.
all-models: $(PROG)
	@tests/all_models.sh $(if $(CONFIG),--base $(CONFIG)) $(filter-out WORKLOAD=% MODE=%,$(SETTINGS))

# Runs one workload in every model, like all-models.
loop: ONLY := LOOP
dot: ONLY := DOT
pi: ONLY := PI
loop dot pi: $(PROG)
	@WORKLOADS=$(ONLY) tests/all_models.sh $(if $(CONFIG),--base $(CONFIG)) $(filter-out WORKLOAD=% MODE=%,$(SETTINGS))

# Runs every workload in every model on an input too small to be worth
# parallelizing. Fields and CONFIG work as in all-models, and CONFIG skips the
# small defaults.
small: $(PROG)
	@tests/all_models.sh $(if $(CONFIG),--base $(CONFIG),SIZE=100 REPETITIONS=10) $(filter-out WORKLOAD=% MODE=%,$(SETTINGS))

# Runs TRACE for each model, or only MODEL, on a small input.
trace: $(PROG)
	@tests/trace_demo.sh $(if $(CONFIG),--base $(CONFIG)) $(SETTINGS)

# Saves stdin as build/input.txt, then runs it the same way as docker-run.
input: $(PROG)
	@if [ -t 0 ]; then echo "Type a config, then press Ctrl-D on a new line:" >&2; fi
	@cat > $(BUILD)/input.txt
	@tests/launch.sh $(BUILD)/input.txt

# The race demo is its own program with its own main, built separately from
# $(PROG). race.cpp is empty unless RACE_DEMO is defined, so it can sit in src/
# and still be compiled into $(PROG) without a second main. It reuses
# monte_carlo from sequential.cpp as the correct answer.
$(RACE): $(RACE_SRCS) $(HDRS) | $(BUILD)
	$(MPICXX) $(CXXFLAGS) $(MPIFLAGS) -DRACE_DEMO -fopenmp -pthread $(RACE_SRCS) -o $@

# Only command-line values count, as with the config fields above.
race_arg = $(if $(filter command line,$(origin $(1))),$($(1)),$(2))

race: $(RACE)
	@$(RACE) $(call race_arg,SIZE,100000) $(call race_arg,THREADS,4) $(call race_arg,SEED,42)

# Runs every case, even after a failure, so one failure doesn't hide others.
test: $(PROG) $(RACE)
	@status=0; count=0; \
	for config in $(CASES); do \
	  name=$${config%.txt}; \
	  case=$$(basename $$name); \
	  out=$(BUILD)/$$case.out; \
	  count=$$((count + 1)); \
	  if [ ! -f $$name.expect ]; then \
	    echo "FAIL  $$case  missing $$name.expect"; status=1; continue; \
	  fi; \
	  np=$$(cat $$name.np 2>/dev/null || true); \
	  case $$case in \
	    race_*) timeout $(TIMEOUT) $(RACE) $$(cat $$config) > $$out 2>&1 ;; \
	    *) NP=$$np timeout $(TIMEOUT) tests/launch.sh $$config > $$out 2>&1 ;; \
	  esac; \
	  code=$$?; \
	  missing=$$(grep -vxF -f $$out $$name.expect || true); \
	  if [ $$code -eq 124 ]; then \
	    echo "FAIL  $$case  timed out after $(TIMEOUT)s"; status=1; \
	  elif [ $$code -ne 0 ]; then \
	    echo "FAIL  $$case  exited with $$code, see $$out"; status=1; \
	  elif [ -n "$$missing" ]; then \
	    echo "FAIL  $$case  output is missing:"; echo "$$missing" | sed 's/^/        /'; status=1; \
	  else \
	    echo "PASS  $$case"; \
	  fi; \
	done; \
	if [ $$count -eq 0 ]; then echo "No test cases in tests/cases yet"; fi; \
	exit $$status

clean:
	rm -rf $(BUILD)

endif
