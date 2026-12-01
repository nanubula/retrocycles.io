# aa-build: the compilers, autotools and libraries of the desktop client's release builds (.github/workflows/desktop-release.yml),
# and the base of aa-sdl3 (web/docker/sdl3.Dockerfile) and aa-win (desktop/win/Dockerfile).
#
#   docker build -t aa-build -f web/docker/build.Dockerfile web/docker
#
# The SDL 1.2 and SDL2 packages stay: they bring the X11, Wayland, sound and image headers that SDL3, SDL3_image and SDL3_mixer
# find when aa-sdl3 builds them.
# ubuntu:22.04, pinned by the digest of its multi-platform index: a release build starts from the same image each time. To move it
# to a newer 22.04 image: docker buildx imagetools inspect ubuntu:22.04, and take the "Digest:" line.
FROM ubuntu:22.04@sha256:b000e69a50ff940390233025e7a337fb8469b509e2334fa4d018ac30f3e18cdb
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    autoconf automake libtool pkg-config bison patch bzip2 make g++ \
    python3 python3-packaging wget git ca-certificates \
    libxml2-dev libzthread-dev libcurl4-openssl-dev zlib1g-dev libpng-dev \
    libsdl1.2-dev libsdl-image1.2-dev libsdl-mixer1.2-dev libgl1-mesa-dev libglu1-mesa-dev \
    libsdl2-dev libsdl2-image-dev libsdl2-mixer-dev \
    cmake ninja-build libssl-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
CMD ["bash"]
