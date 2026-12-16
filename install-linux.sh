#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$ROOT/build"
PREFIX="/usr/local"
INCLUDE="$PREFIX/include/nanones"
LIB="$PREFIX/lib/libnanones.so"
BIN="$PREFIX/bin"
APPS="$PREFIX/share/applications"
ICONS="$PREFIX/share/icons/hicolor/256x256/apps"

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

check_common_dependencies() {
  info "Checking build dependencies"

  check_command "$CC"
  check_command "$CXX"
  check_command "$PKG_CONFIG"
  check_command sudo

  [[ -d "$ROOT/include" ]] || fail "include directory not found"
  [[ -f "$ROOT/include/emulator.h" ]] || fail "include/emulator.h not found"
}

check_lib_dependencies() {
  check_common_dependencies

  for file in "${LIB_C_FILES[@]}" "${LIB_CPP_FILES[@]}"; do
    [[ -f "$ROOT/$file" ]] || fail "Required source file not found: $file"
  done

  success "All library dependencies satisfied"
}

check_exe_dependencies() {
  check_common_dependencies

  check_pkg sdl2
  check_pkg gtk+-3.0

  for file in main.c nestest.c core/cpu.c assets/icon.png; do
    [[ -f "$ROOT/$file" ]] || fail "Required file not found: $file"
  done

  success "All executable dependencies satisfied"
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
    -o "$BUILD/libnanones.so"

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
  info "Installing NanoNES emulator library"

  prepare_build
  compile_library
  install_headers

  sudo mkdir -p "$PREFIX/lib"
  sudo install -m 755 "$BUILD/libnanones.so" "$LIB"
  sudo ldconfig

  success "Library installed: $LIB"
}

install_executable() {
  info "Installing NanoNES emulator executable"

  [[ -f "$LIB" ]] || fail "NanoNES library not installed. Run: $0 lib"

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
    -lnanones \
    -lm \
    -o "$BUILD/nanones"

  info "Compiling nestest"

  "$CC" \
    -std=c23 \
    -O3 \
    -march=native \
    -I"$ROOT/include" \
    "$ROOT/nestest.c" \
    "$ROOT/core/cpu.c" \
    -o "$BUILD/nanones-nestest"

  sudo mkdir -p "$BIN" "$ICONS" "$APPS"
  sudo install -m 755 "$BUILD/nanones" "$BIN/nanones"
  sudo install -m 755 "$BUILD/nanones-nestest" "$BIN/nanones-nestest"
  sudo install -m 644 "$ROOT/assets/icon.png" "$ICONS/nanones.png"

  sudo tee "$APPS/nanones.desktop" >/dev/null <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=NanoNES
Comment=NES Emulator
Exec=$BIN/nanones %f
Icon=nanones
Terminal=false
Categories=Game;Emulator;
MimeType=application/x-nes-rom;
StartupNotify=true
EOF

  sudo chmod 644 "$APPS/nanones.desktop"

  if command -v update-desktop-database >/dev/null 2>&1; then
    sudo update-desktop-database "$APPS" >/dev/null 2>&1 || true
  fi

  if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    sudo gtk-update-icon-cache -f -t "$PREFIX/share/icons/hicolor" >/dev/null 2>&1 || true
  fi

  success "Executable installed successfully"

  printf '\nUsage:\n'
  printf '  nanones <nes-file>\n'
  printf '  nanones-nestest\n'
}

usage() {
  printf 'Usage: %s {lib|exe}\n\n' "$0"
  printf '  lib  Build and install the shared library\n'
  printf '  exe  Build and install the executable and nestest\n'
}

main() {
  cd "$ROOT"

  case "${1:-}" in
    lib)
      check_lib_dependencies
      install_library
      ;;
    exe)
      check_exe_dependencies
      install_executable
      ;;
    *)
      usage
      exit 1
      ;;
  esac
}

main "$@"
