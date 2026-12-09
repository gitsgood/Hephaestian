# WAMR 2.4.6 (WebAssembly Micro Runtime, github.com/bytecodealliance/wasm-micro-runtime), Apache 2.0 with LLVM exceptions.
# Only core/ and build-scripts/ are vendored. This file is ours, not WAMR's: it builds the runtime as one static library.
#
# It has to be its own directory: WAMR's runtime_lib.cmake adds include directories and definitions to the whole
# directory it's included from, and those must not leak into the engine's target.

# What gets built (all of these must be set BEFORE runtime_lib.cmake is included)
set(WAMR_BUILD_PLATFORM "windows")
if (NOT WIN32)
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" WAMR_BUILD_PLATFORM)	# "linux", "darwin"
endif()
# The architecture being built for: on macOS that's CMAKE_OSX_ARCHITECTURES when set (Rosetta, Intel builds on Apple
# Silicon), not the machine running CMake. One architecture at a time: WAMR can't do universal (arm64 + x86_64) builds here.
if (APPLE AND CMAKE_OSX_ARCHITECTURES)
    set(HEPHAESTIAN_WAMR_ARCHITECTURE "${CMAKE_OSX_ARCHITECTURES}")
else()
    set(HEPHAESTIAN_WAMR_ARCHITECTURE "${CMAKE_SYSTEM_PROCESSOR}")
endif()
if (HEPHAESTIAN_WAMR_ARCHITECTURE MATCHES "^(arm64|aarch64|ARM64)$")
    set(WAMR_BUILD_TARGET "AARCH64")
else()
    set(WAMR_BUILD_TARGET "X86_64")
endif()
set(WAMR_BUILD_INTERP 1)		# Runs .wasm files directly: development, and hot reload
set(WAMR_BUILD_FAST_INTERP 1)	# The faster of WAMR's two interpreters (uses a bit more memory)
set(WAMR_BUILD_AOT 1)			# Runs .aot files: scripts compiled ahead of time to machine code by wamrc (shipped games)
set(WAMR_BUILD_JIT 0)			# No compiling at runtime (it would need LLVM inside the engine)
set(WAMR_BUILD_LIBC_BUILTIN 0)	# Scripts get no C library from us: they only see the engine's own functions
set(WAMR_BUILD_LIBC_WASI 0)		# No WASI either (files, clocks, sockets): a script only touches the game through us
set(WAMR_BUILD_REF_TYPES 1)		# Recent Rust emits reference types by default
set(WAMR_BUILD_BULK_MEMORY 1)	# memcpy/memset as single instructions (Rust and AssemblyScript use them)
set(WAMR_BUILD_SIMD 0)			# Not needed yet, and WAMR's fast interpreter has no SIMD on Windows
# Memory accesses are checked in software. The faster hardware check (guard pages) makes WAMR download two more
# libraries (zycore, zydis) from GitHub while configuring on Windows. Revisit when the AOT export pipeline is built.
set(WAMR_DISABLE_HW_BOUND_CHECK 1)

include(${CMAKE_CURRENT_SOURCE_DIR}/build-scripts/runtime_lib.cmake)

add_library(wamr STATIC ${WAMR_RUNTIME_LIB_SOURCE})
target_include_directories(wamr SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/core/iwasm/include)	# SYSTEM: not under our warnings-as-errors
# wasm_export.h marks its functions dllimport on MSVC unless told otherwise: we link it statically, so they're plain functions
target_compile_definitions(wamr INTERFACE WASM_RUNTIME_API_EXTERN=)
if (WIN32)
    target_link_libraries(wamr PUBLIC ntdll)
elseif (NOT APPLE)
    target_link_libraries(wamr PUBLIC m dl pthread)	# Linux (macOS has these inside its system library)
endif()