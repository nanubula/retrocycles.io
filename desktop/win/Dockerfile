# aa-win: aa-build plus mingw-w64 (posix threads), for the Windows client's cross build (desktop/win/build_client_win.sh), and NSIS for its installer
# (desktop/release/installer.nsi).
#
#   docker build -t aa-build -f web/docker/build.Dockerfile web/docker
#   docker build -t aa-win -f desktop/win/Dockerfile desktop/win
FROM aa-build
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix wget xz-utils nsis >/dev/null \
    && update-alternatives --set x86_64-w64-mingw32-g++ /usr/bin/x86_64-w64-mingw32-g++-posix \
    && update-alternatives --set x86_64-w64-mingw32-gcc /usr/bin/x86_64-w64-mingw32-gcc-posix
