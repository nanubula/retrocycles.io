# aa-sdl3: aa-build plus SDL3, SDL3_image and SDL3_mixer built from their release tags, for the
# native client's --enable-sdl3 build. Ubuntu 22.04 has no SDL3 packages.
#
#   docker build -t aa-sdl3 -f web/docker/sdl3.Dockerfile web/docker
#
# aa-sdl3-focal, the Linux release's image: the same on aa-build-focal (Ubuntu 20.04, web/docker/build.Dockerfile), with the
# WebKitGTK 4.0 headers (20.04 has no 4.1) for the older page helper
#
#   docker build -t aa-sdl3-focal --build-arg BUILD_IMAGE=aa-build-focal --build-arg WEBKIT=4.0 -f web/docker/sdl3.Dockerfile web/docker
ARG BUILD_IMAGE=aa-build
FROM ${BUILD_IMAGE}
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    libxmp-dev libegl1-mesa-dev libgles2-mesa-dev libdrm-dev libgbm-dev \
    libxss-dev libxtst-dev libxfixes-dev libxinerama-dev libx11-xcb-dev libdbus-1-dev libudev-dev \
    && rm -rf /var/lib/apt/lists/*

# the Linux client's page helper (desktop/linux/page-host): WebKitGTK (4.1, or 4.0 for the older helper) and GTK 3 headers
# only; each player's distro brings the libraries
ARG WEBKIT=4.1
RUN apt-get update && apt-get install -y --no-install-recommends libwebkit2gtk-${WEBKIT}-dev libgtk-3-dev \
    && rm -rf /var/lib/apt/lists/*

# Wayland window frames: SDL3 loads the player's libdecor where the compositor draws none (GNOME), if it was built with
# libdecor's headers. Ubuntu 22.04 has them (SDL2's packages bring them); 20.04 has no libdecor, so it is built here from
# its release tag, for its headers and pkg-config file. Nothing of it ships
ARG LIBDECOR_TAG=0.2.2
ARG LIBDECOR_COMMIT=7807ae3480f5c6a37c5e8505d94af1e764aaf704
RUN if ! pkg-config --exists libdecor-0; then \
        apt-get update && apt-get install -y --no-install-recommends meson libwayland-dev wayland-protocols libpango1.0-dev libegl-dev \
        && git clone --depth 1 --branch ${LIBDECOR_TAG} https://gitlab.freedesktop.org/libdecor/libdecor.git /tmp/libdecor \
        && test "$(git -C /tmp/libdecor rev-parse HEAD)" = "${LIBDECOR_COMMIT}" \
        && meson setup /tmp/libdecor/build /tmp/libdecor --prefix=/usr/local --libdir=lib -Ddemo=false \
        && ninja -C /tmp/libdecor/build install \
        && rm -rf /tmp/libdecor /var/lib/apt/lists/* && ldconfig \
        && pkg-config --exists libdecor-0; \
    fi

ARG SDL3_TAG=release-3.4.18
ARG SDL3_IMAGE_TAG=release-3.4.8
ARG SDL3_MIXER_TAG=release-3.2.4
# the commits of those tags: a clone that is not at its commit stops the build
ARG SDL3_COMMIT=829a65d769d935c4852f8159e964312c0957260a
ARG SDL3_IMAGE_COMMIT=0891fc30428b518e7d018677bd6fa95c1a50f4c6
ARG SDL3_MIXER_COMMIT=72a81869b45e249e8e67102db4e98dd2441f05a1

RUN git clone --depth 1 --branch ${SDL3_TAG} https://github.com/libsdl-org/SDL.git /tmp/sdl3 \
    && test "$(git -C /tmp/sdl3 rev-parse HEAD)" = "${SDL3_COMMIT}" \
    && cmake -S /tmp/sdl3 -B /tmp/sdl3/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr/local -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_STATIC=OFF \
    && cmake --build /tmp/sdl3/build && cmake --install /tmp/sdl3/build \
    && rm -rf /tmp/sdl3

RUN git clone --depth 1 --branch ${SDL3_IMAGE_TAG} https://github.com/libsdl-org/SDL_image.git /tmp/sdl3_image \
    && test "$(git -C /tmp/sdl3_image rev-parse HEAD)" = "${SDL3_IMAGE_COMMIT}" \
    && cmake -S /tmp/sdl3_image -B /tmp/sdl3_image/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr/local -DSDLIMAGE_VENDORED=OFF -DSDLIMAGE_SAMPLES=OFF -DSDLIMAGE_TESTS=OFF \
        -DSDLIMAGE_AVIF=OFF -DSDLIMAGE_JXL=OFF -DSDLIMAGE_TIF=OFF -DSDLIMAGE_WEBP=OFF \
    && cmake --build /tmp/sdl3_image/build && cmake --install /tmp/sdl3_image/build \
    && rm -rf /tmp/sdl3_image

# music only (fire.xm through libxmp, plus ogg/wav); the game mixes its sound effects itself
RUN git clone --depth 1 --branch ${SDL3_MIXER_TAG} https://github.com/libsdl-org/SDL_mixer.git /tmp/sdl3_mixer \
    && test "$(git -C /tmp/sdl3_mixer rev-parse HEAD)" = "${SDL3_MIXER_COMMIT}" \
    && cmake -S /tmp/sdl3_mixer -B /tmp/sdl3_mixer/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr/local -DSDLMIXER_VENDORED=OFF -DSDLMIXER_SAMPLES=OFF -DSDLMIXER_TESTS=OFF \
        -DSDLMIXER_FLAC=OFF -DSDLMIXER_GME=OFF -DSDLMIXER_MIDI=OFF -DSDLMIXER_OPUS=OFF -DSDLMIXER_WAVPACK=OFF \
        -DSDLMIXER_MOD=ON -DSDLMIXER_MOD_XMP=ON -DSDLMIXER_VORBIS=ON \
    && cmake --build /tmp/sdl3_mixer/build && cmake --install /tmp/sdl3_mixer/build \
    && rm -rf /tmp/sdl3_mixer \
    && ldconfig

# the Linux client's resource downloads (desktop/release/build_client_linux.sh): GnuTLS headers for its static libcurl, and
# nettle's static library, xz for the source tarballs; each player's distro brings libgnutls.so.30
RUN apt-get update && apt-get install -y --no-install-recommends libgnutls28-dev nettle-dev xz-utils \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
CMD ["bash"]
