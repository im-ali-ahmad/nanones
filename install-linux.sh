#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$ROOT/build"
PREFIX="/usr/local"
INCLUDE="$PREFIX/include/nes"
LIB="$PREFIX/lib/libnes.so"
BIN="$PREFIX/bin"

CC="${CC:-cc}"
CXX="${CXX:-c++}"
PKG_CONFIG="${PKG_CONFIG:-pkg-config}"

LIB_C_FILES=(
    emulator.c
    core/apu.c
    core/cpu.c
    core/mmu.c
    core/ppu.c
    core/cartridge/cartridge.c
)

LIB_CPP_FILES=(
    core/cartridge/mapper.cpp
)

RED=$'\033[31m'
GREEN=$'\033[32m'
BLUE=$'\033[34m'
RESET=$'\033[0m'

fail() {
    printf '%sError: %s%s\n' "$RED" "$*" "$RESET" >&2
    exit 1
}

info() {
    printf '%s==> %s%s\n' "$BLUE" "$*" "$RESET"
}

success() {
    printf '%s==> %s%s\n' "$GREEN" "$*" "$RESET"
}

check_command() {
    command -v "$1" >/dev/null 2>&1 || fail "Missing dependency: $1"
}

check_pkg() {
    "$PKG_CONFIG" --exists "$1" || fail "Missing dependency: $1"
}

cleanup() {
    rm -rf -- "$BUILD"
}

trap cleanup EXIT

check_dependencies() {
    info "Checking build dependencies"

    check_command "$CC"
    check_command "$CXX"
    check_command "$PKG_CONFIG"
    check_command sudo

    check_pkg sdl2
    check_pkg gtk+-3.0

    for file in "${LIB_C_FILES[@]}" "${LIB_CPP_FILES[@]}" main.c nestest.c; do
        [[ -f "$ROOT/$file" ]] || fail "Required source file not found: $file"
    done

    [[ -d "$ROOT/include" ]] || fail "include directory not found"
    [[ -f "$ROOT/include/emulator.h" ]] || fail "include/emulator.h not found"

    success "All dependencies satisfied"
}

prepare_build() {
    rm -rf -- "$BUILD"
    mkdir -p "$BUILD"
}

compile_library() {
    local index=0
    local file

    info "Compiling C sources"

    for file in "${LIB_C_FILES[@]}"; do
        printf '  %s\n' "$file"

        "$CC" \
            -std=c23 \
            -O3 \
            -march=native \
            -fPIC \
            -I"$ROOT/include" \
            -I"$ROOT" \
            -c "$ROOT/$file" \
            -o "$BUILD/$index.o"

        index=$((index + 1))
    done

    info "Compiling C++ sources"

    for file in "${LIB_CPP_FILES[@]}"; do
        printf '  %s\n' "$file"

        "$CXX" \
            -std=c++23 \
            -O3 \
            -march=native \
            -fPIC \
            -I"$ROOT/include" \
            -I"$ROOT" \
            -c "$ROOT/$file" \
            -o "$BUILD/$index.o"

        index=$((index + 1))
    done

    info "Linking shared library"

    "$CXX" \
        -shared \
        -O3 \
        -march=native \
        -fPIC \
        "$BUILD"/*.o \
        -o "$BUILD/libnes.so"

    success "Library compiled successfully"
}

install_headers() {
    info "Installing headers"

    sudo mkdir -p \
        "$INCLUDE/core/cartridge/mappers" \
        "$INCLUDE/core/cpu"

    sudo cp -aL "$ROOT/include/emulator.h" "$INCLUDE/"
    sudo cp -aL "$ROOT/include/core/." "$INCLUDE/core/"

    success "Headers installed"
}

install_library() {
    info "Installing NES emulator library"

    prepare_build
    compile_library
    install_headers

    sudo mkdir -p "$PREFIX/lib"
    sudo install -m 755 "$BUILD/libnes.so" "$LIB"
    sudo ldconfig

    success "Library installed: $LIB"
}

install_executable() {
    info "Installing NES emulator executable"

    [[ -f "$LIB" ]] || fail "NES library not installed. Run: $0 lib"

    prepare_build

    info "Compiling executable"

    "$CC" \
        -std=c23 \
        -O3 \
        -march=native \
        -I"$ROOT/include" \
        -L"$PREFIX/lib" \
        -Wl,-rpath,"$PREFIX/lib" \
        "$ROOT/main.c" \
        $("$PKG_CONFIG" --cflags --libs sdl2 gtk+-3.0) \
        -lnes \
        -lm \
        -o "$BUILD/nes"

    info "Compiling nestest"

    "$CC" \
        -std=c23 \
        -O3 \
        -march=native \
        -I"$ROOT/include" \
        "$ROOT/nestest.c" \
        "$ROOT/core/cpu.c" \
        -o "$BUILD/nes-nestest"

    sudo mkdir -p "$BIN"
    sudo install -m 755 "$BUILD/nes" "$BIN/nes"
    sudo install -m 755 "$BUILD/nes-nestest" "$BIN/nes-nestest"

    success "Executable installed successfully"

    printf '\nUsage:\n'
    printf '  nes <nes-file>\n'
    printf '  nes-nestest\n'
}

usage() {
    printf 'Usage: %s {lib|exe}\n\n' "$0"
    printf '  lib    Build and install the shared library\n'
    printf '  exe    Build and install the executable and nestest\n'
}

main() {
    cd "$ROOT"

    case "${1:-}" in
        lib)
            check_dependencies
            install_library
            ;;
        exe)
            check_dependencies
            install_executable
            ;;
        *)
            usage
            exit 1
            ;;
    esac
}

main "$@"
