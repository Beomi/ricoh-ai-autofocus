#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Run from the repository root. Everything goes in the ignored work directory.
set -euo pipefail
work=${1:-.verify/toolchain}
mkdir -p "$work"
cd "$work"
src=llvm-project-19.1.7.src
if [ ! -f llvm.tar.xz ]; then
  curl -fLsS --retry 3 "https://github.com/llvm/llvm-project/releases/download/llvmorg-19.1.7/$src.tar.xz" -o llvm.tar.xz
fi
echo '82401fea7b79d0078043f7598b835284d6650a75b93e64b6f761ea7b63097501  llvm.tar.xz' | shasum -a 256 -c -
if [ ! -d "$src" ]; then tar xf llvm.tar.xz; fi
sdk=edd18ad591c79d6dd4ab74a718caca49d21d8fa2
if [ ! -d emsdk ]; then
  git init -q emsdk
  git -C emsdk fetch -q --depth 1 https://github.com/emscripten-core/emsdk.git "$sdk"
  git -C emsdk checkout -q --detach "$sdk"
fi
test "$(git -C emsdk rev-parse HEAD)" = "$sdk"
(cd emsdk && ./emsdk install 4.0.15 && ./emsdk activate 4.0.15)
if [ ! -d .venv ]; then python3 -m venv .venv; fi
.venv/bin/python -m pip install ninja==1.13.2 cmake==3.31.6
source .venv/bin/activate
cmake -S "$src/llvm" -B native -G Ninja -DLLVM_TARGETS_TO_BUILD=ARM -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O1 -DNDEBUG" -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_LIBXML2=OFF
ninja -C native -j8 llvm-tblgen
set +u
source emsdk/emsdk_env.sh
emcmake cmake -S "$src/llvm" -B wasm -G Ninja \
-DLLVM_ENABLE_PROJECTS=lld -DLLVM_TARGETS_TO_BUILD=ARM -DLLVM_TARGET_ARCH=ARM \
-DLLVM_HOST_TRIPLE=wasm32-unknown-emscripten -DLLVM_DEFAULT_TARGET_TRIPLE=armv7-linux-gnueabi \
-DLLVM_TABLEGEN="$PWD/native/bin/llvm-tblgen" -DLLVM_NATIVE_TOOL_DIR="$PWD/native/bin" \
-DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-Oz -DNDEBUG" \
-DLLVM_ENABLE_THREADS=OFF -DLLVM_ENABLE_BACKTRACES=OFF -DLLVM_ENABLE_CRASH_OVERRIDES=OFF \
-DLLVM_ENABLE_PIC=OFF -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_ENABLE_LIBXML2=OFF \
-DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_ZLIB=OFF \
-DLLVM_BUILD_TOOLS=OFF -DLLVM_ENABLE_TERMINFO=OFF -DLLVM_ENABLE_PLUGINS=OFF \
-DLLVM_ENABLE_LIBPFM=OFF -DLLVM_ENABLE_OCAMLDOC=OFF -DLLVM_ENABLE_BINDINGS=OFF \
-DCMAKE_EXE_LINKER_FLAGS="-sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=8388608 -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=tool -sEXPORTED_RUNTIME_METHODS=FS,callMain,ENV -sINVOKE_RUN=0 -sENVIRONMENT=worker,node -sDYNAMIC_EXECUTION=0 -sEXIT_RUNTIME=0 -sFORCE_FILESYSTEM=1"
ninja -C wasm -j6 llvm-mc lld
