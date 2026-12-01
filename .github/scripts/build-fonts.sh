#!/usr/bin/env bash
set -euo pipefail

mkdir -p "$1"
work=$(cd "$1" && pwd -P)
prefix="$work/install"
if command -v cygpath >/dev/null; then
  prefix=$(cygpath -am "$prefix")
fi

fetch() {
  local source="$1" url="$2" digest="$3"
  mkdir -p "$work/$source"
  curl --fail --silent --show-error --location --retry 3 "$url" -o "$work/$source.tar.gz"
  if command -v sha256sum >/dev/null; then
    printf '%s  %s\n' "$digest" "$work/$source.tar.gz" | sha256sum -c -
  else
    printf '%s  %s\n' "$digest" "$work/$source.tar.gz" | shasum -a 256 -c -
  fi
  tar -xzf "$work/$source.tar.gz" -C "$work/$source" --strip-components=1
}

fetch freetype https://codeload.github.com/freetype/freetype/tar.gz/refs/tags/VER-2-15-0 \
  87c7f1f8699b91e89f773f7dcfa505b044e1dae67f62a55d4e29c3afdcac4fb8
fetch harfbuzz https://codeload.github.com/harfbuzz/harfbuzz/tar.gz/refs/tags/10.2.0 \
  11749926914fd488e08e744538f19329332487a6243eec39ef3c63efa154a578

options=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF
  -DCMAKE_POSITION_INDEPENDENT_CODE=ON "-DCMAKE_INSTALL_PREFIX=$prefix"
  -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_INCLUDEDIR=include)
cmake -S "$work/freetype" -B "$work/freetype-build" "${options[@]}" \
  -DFT_DISABLE_ZLIB=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_PNG=ON \
  -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_HVF=ON
cmake --build "$work/freetype-build" --target install --parallel 2
cmake -S "$work/harfbuzz" -B "$work/harfbuzz-build" "${options[@]}" \
  "-DCMAKE_PREFIX_PATH=$prefix" -DHB_HAVE_FREETYPE=ON -DHB_HAVE_CORETEXT=OFF \
  -DHB_BUILD_SUBSET=OFF -DHB_BUILD_UTILS=OFF
cmake --build "$work/harfbuzz-build" --target install --parallel 2
