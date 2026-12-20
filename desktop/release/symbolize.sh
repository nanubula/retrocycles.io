#!/bin/bash
# Turns a desktop client crash report (src/tron/gCrashReportCore.h) into functions and lines, with the game binary of that release before
# strip. The release workflow attaches it to each GitHub release desktop.N, beside the packages (never in a package or the manifest):
#   retrocycles-<version>-symbols-windows-x64.exe.gz, retrocycles-<version>-symbols-linux-x64.gz, retrocycles-<version>-symbols-macos-arm64.gz or -macos-x64.gz
#   gh release download desktop.N --repo nanubula/retrocycles.io --pattern '*-symbols-*'
#
#   symbolize.sh <report.txt> <kept binary, or its .gz> [--force]
#
# The report's build id must be the binary's: the GNU build id (ELF), the CodeView GUID and age that ld --build-id writes (PE), or the
# LC_UUID (Mach-O). Another binary gives wrong functions, so a different id stops here; --force goes on anyway.
# Only frames of the binary's own module are resolved; the others (system libraries, drivers) stay module + offset.
# Tools: llvm-symbolizer if it is on PATH; else addr2line (x86_64-w64-mingw32-addr2line for a Windows exe) and readelf/objdump.
# A report that symbolize.sh gives through the platform's admin page: copy its lines into a file in the same form.
set -e
report=${1:?usage: symbolize.sh <report.txt> <kept binary> [--force]}
bin=${2:?usage: symbolize.sh <report.txt> <kept binary> [--force]}
force=${3:-}
[ -f "$report" ] || { echo "no report: $report" >&2; exit 2; }
[ -f "$bin" ] || { echo "no binary: $bin" >&2; exit 2; }
# a report written on Windows and opened there may have CRs
field() { tr -d '\r' < "$report" | sed -n "s/^$1 //p" | head -1; }
want=$(field build)
if [ "${bin%.gz}" != "$bin" ]; then
  plain=$(mktemp)
  trap 'rm -f "$plain"' EXIT
  gzip -dc "$bin" > "$plain"
  bin=$plain
fi

magic=$(od -An -tx1 -N4 "$bin" | tr -d ' \n')
case "$magic" in
7f454c46) kind=elf ;;
4d5a*) kind=pe ;;
cffaedfe) kind=macho ;;
*) echo "not an ELF, PE or Mach-O file: $bin" >&2; exit 2 ;;
esac
# the frames name the game by its file name in the package, whatever the kept file is called
module=armagetronad
[ $kind = pe ] && module=armagetronad.exe

have() { command -v "$1" > /dev/null 2>&1; }
objdump_pe() { if have x86_64-w64-mingw32-objdump; then x86_64-w64-mingw32-objdump "$@"; else objdump "$@"; fi; }

# the binary's build id, and the address its offsets count from
case $kind in
elf)
  id=$(readelf -n "$bin" | sed -n 's/.*Build ID: *//p' | head -1)
  # the lowest PT_LOAD address: 0 for a PIE, 0x400000 for an old fixed one. dladdr's base is that segment's place in memory.
  base=$(readelf -lW "$bin" | awk '$1 == "LOAD" { print $3 }' | sort | head -1)
  ;;
pe)
  line=$(objdump_pe -p "$bin" | grep -o "format RSDS signature [0-9a-f]* age [0-9]*" | head -1)
  [ -n "$line" ] && id=$(echo "$line" | awk '{ printf "%s%x", $4, $6 }')
  # offsets are from the module's base, which is ImageBase in the file
  base=0x$(objdump_pe -p "$bin" | awk '$1 == "ImageBase" { print $2 }')
  ;;
macho)
  if have dwarfdump; then
    id=$(dwarfdump --uuid "$bin" | awk '/UUID:/ { print $2; exit }')
  else
    id=$(llvm-objdump --macho -p "$bin" | awk '/cmd LC_UUID/ { getline; getline; print $2; exit }')
  fi
  id=$(echo "$id" | tr -d '-' | tr 'A-F' 'a-f')
  # __TEXT's vmaddr: dladdr's base is the Mach-O header, at the start of __TEXT
  base=$( (otool -l "$bin" 2>/dev/null || llvm-objdump --macho -p "$bin") | awk '/segname __TEXT/ { getline; print $2; exit }')
  ;;
esac

echo "report: $(field release), $(field os) $(field osversion), $(field kind) $(field code), $(field where), uptime $(field uptime) s"
echo "gpu: $(field gpu); quality: $(field quality)"
if [ "$id" != "$want" ]; then
  echo "build id: the report says ${want:-nothing}, $bin has ${id:-none}" >&2
  [ "$force" = --force ] || { echo "not the binary of this report (--force to go on)" >&2; exit 3; }
  echo "going on with a binary of another build: the functions can be wrong" >&2
else
  echo "build id $id: the report's binary"
fi

resolve() { # address
  if have llvm-symbolizer; then
    llvm-symbolizer --obj="$bin" --pretty-print --inlines "$1" | sed '/^$/d'
  elif [ $kind = pe ] && have x86_64-w64-mingw32-addr2line; then
    x86_64-w64-mingw32-addr2line -f -C -i -p -e "$bin" "$1"
  else
    addr2line -f -C -i -p -e "$bin" "$1"
  fi
}

n=0
tr -d '\r' < "$report" | sed -n 's/^frame //p' | while read -r name offset; do
  if [ "$name" = "$module" ]; then
    # a frame below the first is a return address: the call is the byte before it
    address=$(( base + offset - ( n > 0 ? 1 : 0 ) ))
    printf '#%-2d %s+%s  ' "$n" "$name" "$offset"
    resolve "$(printf '0x%x' $address)" | sed '2,$s/^/      /'
  else
    printf '#%-2d %s+%s\n' "$n" "$name" "$offset"
  fi
  n=$((n + 1))
done
