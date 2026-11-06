# Toolchain for building and testing all four implementations. The source is
# mounted in at run time, so this image holds no project code.
FROM ubuntu:24.04@sha256:fe81560990fae86dc4743202b2cb4d3df98d0bcf949173cecef15ce1127ef852

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
       g++ make libopenmpi-dev openmpi-bin \
    && rm -rf /var/lib/apt/lists/*

# Tells the Makefile it can build here.
ENV IN_CONTAINER=1

# The container runs as the host user, who has no home directory in the image.
ENV HOME=/tmp

# Allow NP to exceed the CPUs given to Docker, and turn off a shared memory
# transport that containers block by default.
ENV OMPI_MCA_rmaps_base_oversubscribe=1
ENV OMPI_MCA_btl_vader_single_copy_mechanism=none

WORKDIR /work
