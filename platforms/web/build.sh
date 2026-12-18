#!/usr/bin/env bash
set -eo pipefail
cd "$(dirname "$0")/../.."

mode=site
standalone=OFF
target=app_web_build
if [[ $1 == standalone ]]; then
    mode=standalone
    standalone=ON
    shift
    if [[ $1 == tab5 || $1 == tab5x ]]; then
        target="standalone_$1"
        shift
    fi
fi
if (( $# )); then
    echo "Usage: $0 [standalone [tab5|tab5x]]" >&2
    exit 2
fi

version=4.0.23
sdk="$PWD/.cache/emsdk"
cache="$PWD/.cache/web"
export HOME="$cache/home" TMPDIR="$cache/tmp" XDG_CACHE_HOME="$cache" npm_config_cache="$cache/npm"
mkdir -p "$HOME" "$TMPDIR"

if [[ ! -d "$sdk" ]]; then
    git clone --depth 1 --branch "$version" https://github.com/emscripten-core/emsdk.git "$sdk"
fi
if [[ ! -x "$sdk/upstream/emscripten/emcc" || ! -f "$sdk/.emscripten" ]]; then
    "$sdk/emsdk" install "$version"
    "$sdk/emsdk" activate "$version"
fi
if ! grep -Fxq "\"$version\"" "$sdk/upstream/emscripten/emscripten-version.txt"; then
    echo "Expected Emscripten $version in $sdk" >&2
    exit 1
fi
unset CMAKE_TOOLCHAIN_FILE
source "$sdk/emsdk_env.sh" >/dev/null
export EM_CONFIG="$sdk/.emscripten" EM_CACHE="$sdk/upstream/emscripten/cache"

build="build/web/cmake/$mode"
"$sdk/upstream/emscripten/emcmake" cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DTAB5_WEB_STANDALONE="$standalone" -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$PWD/build/web/$mode"
cmake --build "$build" --target "$target" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-8}"
