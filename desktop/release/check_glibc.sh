#!/bin/bash
# The Linux packages run on Ubuntu 20.04 and Debian 11 (glibc 2.31, libstdc++ of GCC 10) and every newer system: no ELF file
# of the game folders or the launcher may need a newer glibc or libstdc++ symbol version. The 4.1 page helper,
# retrocycles-page-host, is built on Ubuntu 22.04 and runs only where WebKitGTK 4.1 is, which no system with an older
# glibc has: it is left out. desktop-release.yml runs this on the built folders.
#
#   check_glibc.sh <glibc max> <libstdc++ max> <file or folder>...      e.g. check_glibc.sh 2.31 3.4.28 build/dist build/launcher
set -e
glibc=${1:?usage: check_glibc.sh <glibc max> <libstdc++ max> <file or folder>...}
glibcxx=${2:?usage: check_glibc.sh <glibc max> <libstdc++ max> <file or folder>...}
shift 2
[ $# -gt 0 ] || { echo "check_glibc.sh: no files" >&2; exit 2; }
newer() { # version, max: true if version > max
  [ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -1)" = "$1" ]
}
bad=0 files=0
while IFS= read -r -d '' f; do
  [ "$(head -c4 "$f" | od -An -c | tr -d ' \n')" = '177ELF' ] || continue
  [ "$(basename "$f")" = retrocycles-page-host ] && continue
  files=$((files + 1))
  symbols=$(objdump -T "$f" 2>/dev/null || true)
  c=$(grep -o 'GLIBC_[0-9.]*[0-9]' <<< "$symbols" | sed 's/GLIBC_//' | sort -uV | tail -1)
  x=$(grep -o 'GLIBCXX_[0-9.]*[0-9]' <<< "$symbols" | sed 's/GLIBCXX_//' | sort -uV | tail -1)
  if { [ -n "$c" ] && newer "$c" "$glibc"; } || { [ -n "$x" ] && newer "$x" "$glibcxx"; }; then
    echo "FAIL $f needs glibc ${c:-none}, libstdc++ ${x:-none}"
    bad=1
  else
    echo "ok   $f: glibc ${c:-none}, libstdc++ ${x:-none}"
  fi
done < <(find "$@" -type f -print0)
[ "$files" -gt 0 ] || { echo "check_glibc.sh: no ELF files in $*" >&2; exit 2; }
exit $bad
