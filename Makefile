# Builds and tests the program in src/, which runs the LOOP, DOT, and PI
# workloads sequentially or with std::thread, OpenMP, or MPI, as chosen by a
# config on stdin.
#
# Everything runs in the Docker image, so the whole group gets the same
# toolchain. From the host:
#
#   make                                      build the program
#   make docker-run CONFIG=tests/cases/x.txt  run one config
#   make docker-test                          run every case in tests/cases
#   make docker-shell                         open a shell in the container
#   make docker-clean                         remove build/
#
# tests/launch.sh starts the program under mpirun when the config's mode needs
# MPI, with PROCESSES ranks. NP=n overrides that rank count, and NP=0 runs
# without mpirun, e.g. to test a mismatched or missing launcher:
#
#   make docker-run CONFIG=tests/cases/x.txt NP=2
#
# Each test case is tests/cases/NAME.txt, a config, and NAME.expect, lines
# that must all appear in the output. An optional NAME.np holds an NP value.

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

HOST_BLOCKED := all run test clean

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

.PHONY: all run test clean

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
ifndef CONFIG
	@echo "Pick a config to run: make docker-run CONFIG=tests/cases/NAME.txt" >&2
	@exit 1
else
	@tests/launch.sh $(CONFIG)
endif

# Runs every case, even after a failure, so one failure doesn't hide others.
test: $(PROG)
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
	  NP=$$np timeout $(TIMEOUT) tests/launch.sh $$config > $$out 2>&1; \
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
