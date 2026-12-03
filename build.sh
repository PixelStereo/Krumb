#!/usr/bin/env bash
# Builds Krumb locally and opens it. macOS, Linux, or Windows with Git Bash.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

config=Release
run=1
build_dir=build
cmake_args=()
while [[ $# -gt 0 ]]; do
    case "$1" in
        --debug) config=Debug ;;
        --no-run) run=0 ;;
        --build-dir)
            [[ $# -ge 2 && -n "$2" ]] || { echo "Missing build directory" >&2; exit 2; }
            build_dir="$2"
            shift ;;
        -D*) cmake_args+=("$1") ;;
        -h|--help)
            echo "Usage: ./build.sh [--debug] [--no-run] [--build-dir DIRECTORY] [-DNAME=VALUE ...]"
            exit 0 ;;
        *) echo "Unknown argument: $1" >&2; exit 2 ;;
    esac
    shift
done

if [[ ! -f third_party/pxs-qt/CMakeLists.txt ]]; then
    git submodule update --init --recursive
fi

platform=$(uname -s)
case "$platform" in
    Darwin)
        if [[ -z "${CMAKE_PREFIX_PATH:-}" ]] && command -v brew >/dev/null 2>&1 &&
           qt_prefix=$(brew --prefix qt 2>/dev/null) &&
           [[ -f "$qt_prefix/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
            cmake_args=(-DCMAKE_PREFIX_PATH="$qt_prefix" ${cmake_args[@]+"${cmake_args[@]}"})
        fi ;;
    Linux|MINGW*|MSYS*|CYGWIN*) ;;
    *) echo "Unsupported platform: $platform" >&2; exit 1 ;;
esac

cmake -S . -B "$build_dir" -DCMAKE_BUILD_TYPE="$config" ${cmake_args[@]+"${cmake_args[@]}"}
cmake --build "$build_dir" --config "$config" --parallel

# The name carries the version: "Krumb 0.1.0+3", written by the configure step
app_name=$(sed -n 's/.*"name":"\([^"]*\)".*/\1/p' "$build_dir/application.json")
[[ -n "$app_name" ]] || { echo "Missing application name" >&2; exit 1; }

if [[ "$platform" == Darwin ]]; then
    app="$build_dir/$app_name.app"
    [[ -d "$app" ]] || app="$build_dir/$config/$app_name.app"
    [[ -d "$app" ]] || { echo "Missing $app" >&2; exit 1; }
    echo "Built $app"
    if [[ "$run" == 1 ]]; then open -n "$app"; fi
else
    app="$build_dir/$app_name"
    [[ -f "$app" ]] || app="$build_dir/$config/$app_name.exe"
    [[ -f "$app" ]] || app="$build_dir/$app_name.exe"
    [[ -f "$app" ]] || { echo "Missing $app" >&2; exit 1; }
    echo "Built $app"
    if [[ "$run" == 1 ]]; then "$app" & fi
fi
