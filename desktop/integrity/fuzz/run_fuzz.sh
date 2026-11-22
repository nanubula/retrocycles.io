#!/bin/bash
# Fuzzes the challenge parser, the other formats, the fixed check and the image reader with libFuzzer, ASan and UBSan. Runs in the aa-dev image or any Debian-like image with apt.
#   run_fuzz.sh <seconds> <work folder>
# A crash leaves a file crash-* in <work folder> and a non-zero exit. CI runs this with a short time; a person runs it longer.
set -e
seconds=${1:-60}
work=${2:-/tmp/fuzz}
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../../src
if ! command -v clang++ >/dev/null 2>&1; then
  apt-get update -qq >/dev/null && apt-get install -y -qq clang >/dev/null
fi
mkdir -p "$work/corpus"
python3 "$here/make_seeds.py" "$work/corpus"
cd "$work"
flags="-g -O1 -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined"
clang -g -O1 -fsanitize=fuzzer-no-link,address,undefined -c "$src/thirdparty/monocypher/monocypher.c" -o m.o
clang -g -O1 -fsanitize=fuzzer-no-link,address,undefined -I"$src/thirdparty/monocypher" -c "$src/thirdparty/monocypher/optional/monocypher-ed25519.c" -o e.o
clang++ $flags -std=c++17 -I"$src/tron" -isystem "$src/thirdparty/monocypher" -isystem "$src/thirdparty/monocypher/optional" \
  "$here/fuzz_integrity.cpp" "$src/tron/gIntegrityImage.cpp" "$src/tron/gIntegrityProtocol.cpp" m.o e.o -o fuzz_integrity
# a -timeout of its own: a run that takes over 5 seconds is a bug as well, since the parser's limits bound every check
./fuzz_integrity -max_total_time="$seconds" -max_len=1200 -timeout=5 -rss_limit_mb=1500 -print_final_stats=1 corpus 2>&1 | tail -25
