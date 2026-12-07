#!/usr/bin/env bash
#
# mayhem/build.sh -- build MPD's fuzz harnesses (sanitized) and its own gtest suite (normal flags).
#
# 1) output/fuzz: upstream's meson build with $SANITIZER_FLAGS $DEBUG_FLAGS and SanCov
#    (-fsanitize=fuzzer-no-link), so all of MPD's static libraries and objects are instrumented.
# 2) Each harness in mayhem/fuzz/ (plus upstream's test/fuzzer/FuzzCueParser.cxx) is compiled with
#    the same flags meson used and linked against those libraries, once with $LIB_FUZZING_ENGINE
#    (/mayhem/<name>) and once with $STANDALONE_FUZZ_MAIN (/mayhem/<name>-standalone).
# 3) output/test: upstream's test suite (-Dtest=true, gtest) with normal flags; mayhem/test.sh runs it.
# Build dirs live under output/, which upstream's .gitignore already ignores.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

MESON_OPTS=(-Ddocumentation=disabled -Dsystemd=disabled --wrap-mode=nodownload)

# ---- 1) sanitized + SanCov build of MPD itself -------------------------------------------------
FUZZ_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link"
B=output/fuzz
if [ ! -f "$B/build.ninja" ]; then
  CFLAGS="$FUZZ_FLAGS" CXXFLAGS="$FUZZ_FLAGS" LDFLAGS="$SANITIZER_FLAGS" \
    meson setup "${MESON_OPTS[@]}" -Dbuildtype=plain -Dtest=false "$B"
fi
ninja -C "$B" -j"$MAYHEM_JOBS"

# All of mpd's own objects except main(), as an archive the harnesses can pull from.
rm -f "$B/libmpd_objs.a"
find "$B/mpd.p" -name '*.o' ! -name 'src_Main.cxx.o' -print0 | sort -z | xargs -0 ar rcs "$B/libmpd_objs.a"

# Compile flags: exactly what meson used for an mpd source file (include dirs, defines, warnings).
read -r -a CXXF < <(cd "$B" && python3 - <<'PY'
import json, shlex
for e in json.load(open("compile_commands.json")):
    if e["file"].endswith("src/SongSave.cxx"):
        a = shlex.split(e["command"])[1:]
        out, skip = [], False
        for x in a:
            if skip: skip = False; continue
            if x in ("-MQ", "-MF", "-o"): skip = True; continue
            if x in ("-MD", "-c") or x.endswith(".cxx"): continue
            if x.startswith("-I") and not x.startswith("-I/"): x = "-I$B/" + x[2:]
            out.append(x)
        print(" ".join(x for x in out if x != "-fdiagnostics-color=always")); break
PY
)
CXXF=("${CXXF[@]//\$B/$SRC/$B}")
# The UPnP harness includes libupnp headers (mpd itself takes them from the upnp static lib's flags).
read -r -a UPNP_CFLAGS < <(pkg-config --cflags libupnp)
CXXF+=("${UPNP_CFLAGS[@]}")

# Link line: the static libraries and system libraries meson links mpd with.
LINK_LIBS=$(cd "$B" && sed -n '/^build mpd:/,/LINK_ARGS/p' build.ninja | sed -n 's/^ *LINK_ARGS = //p' \
  | grep -o -- '-Wl,--start-group.*-Wl,--end-group' \
  | sed "s#-Wl,--start-group#-Wl,--start-group $SRC/$B/libmpd_objs.a#; s# \([a-z][a-z_/]*\.a\)# $SRC/$B/\1#g")

OBJ=$B/harness
mkdir -p "$OBJ"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OBJ/lsan_off.o"

# Helper sources from upstream's tree that the harnesses reuse (not in any library).
$CXX "${CXXF[@]}" -c test/decoder/DecoderUtil.cxx -o "$OBJ/DecoderUtil.o"
$CXX "${CXXF[@]}" -c src/tag/IcyMetaDataParser.cxx -o "$OBJ/IcyMetaDataParser.o"

build_harness() { # name source extra-objs...
  local name=$1 src=$2; shift 2
  $CXX "${CXXF[@]}" -c "$src" -o "$OBJ/$name.o"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OBJ/$name.o" "$@" "$OBJ/lsan_off.o" \
    $LINK_LIBS -pthread -o "/mayhem/$name"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OBJ/$name.o" "$@" "$OBJ/lsan_off.o" "$OBJ/standalone_main.o" \
    $LINK_LIBS -pthread -o "/mayhem/$name-standalone"
}

build_harness FuzzCueParser    test/fuzzer/FuzzCueParser.cxx
build_harness FuzzPlaylist     mayhem/fuzz/FuzzPlaylist.cxx
build_harness FuzzDecoder      mayhem/fuzz/FuzzDecoder.cxx "$OBJ/DecoderUtil.o"
build_harness FuzzSongFilter   mayhem/fuzz/FuzzSongFilter.cxx
build_harness FuzzTagScan      mayhem/fuzz/FuzzTagScan.cxx
build_harness FuzzDatabaseLoad mayhem/fuzz/FuzzDatabaseLoad.cxx
build_harness FuzzIcyParser    mayhem/fuzz/FuzzIcyParser.cxx "$OBJ/IcyMetaDataParser.o"
build_harness FuzzConfigFile   mayhem/fuzz/FuzzConfigFile.cxx
build_harness FuzzArchive      mayhem/fuzz/FuzzArchive.cxx
build_harness FuzzUpnpXml      mayhem/fuzz/FuzzUpnpXml.cxx

# ---- 3) upstream's own test suite, normal flags -------------------------------------------------
T=output/test
if [ ! -f "$T/build.ninja" ]; then
  env -u CFLAGS -u CXXFLAGS -u LDFLAGS CFLAGS="$COVERAGE_FLAGS" CXXFLAGS="$COVERAGE_FLAGS" LDFLAGS="$COVERAGE_FLAGS" \
    meson setup "${MESON_OPTS[@]}" -Dbuildtype=debugoptimized -Dtest=true "$T"
fi
ninja -C "$T" -j"$MAYHEM_JOBS"
