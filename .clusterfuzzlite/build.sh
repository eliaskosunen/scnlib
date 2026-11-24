#!/usr/bin/env bash

set -xeu

mkdir build
cd build

cmake .. \
  -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_STANDARD=23 \
  -DSCN_DISABLE_TOP_PROJECT=ON -DSCN_FUZZING=ON \
  -DSCN_FUZZING_LDFLAGS="$LIB_FUZZING_ENGINE" \
  -DSCN_REGEX_BACKEND=re2

cmake --build .

fuzz_src_dir="$(pwd)/../tests/fuzz"

# Dictionaries and seed corpora
copy_target() {
  target="$1"
  data_to_use="$2"

  cp "$(pwd)/tests/fuzz/scn_fuzz_$target" "$OUT"

  # A data name of - means that the fuzzer has no dictionary or seed corpus.
  if [ "$data_to_use" != "-" ]; then
    cp "$fuzz_src_dir/dictionaries/$data_to_use.txt" "$OUT/scn_fuzz_$target.dict"

    zip "$OUT/scn_fuzz_${target}_seed_corpus.zip" "$fuzz_src_dir"/seed-corpora/"$data_to_use"/*
  fi
}

while read -r target data_to_use; do
  case "$target" in
  "" | "#"*) continue ;;
  esac
  copy_target "$target" "$data_to_use"
done <"$fuzz_src_dir/fuzzers.txt"
