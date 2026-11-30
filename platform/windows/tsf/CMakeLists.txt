cmake_minimum_required(VERSION 3.20)
project(liyanasekara_tsf LANGUAGES CXX)

# The TSF headers and the Rust staticlib must agree on the MSVC ABI and the C
# runtime, so the MinGW toolchain is deliberately rejected here.
if(NOT MSVC)
    message(FATAL_ERROR "liyanasekara_tsf must be built with MSVC (use the Visual Studio or Ninja generator with cl.exe)")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Rust is built with +crt-static, so the shim must be /MT to match. Two CRT
# instances in one DLL corrupts the heap.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(RUST_TARGET_DIR "${REPO_ROOT}/target" CACHE PATH "cargo target directory")
set(RUST_PROFILE "release" CACHE STRING "cargo profile that produced the engine staticlib")

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(RUST_TRIPLE "x86_64-pc-windows-msvc")
    set(TARGET_NAME "tip_x64")
else()
    set(RUST_TRIPLE "i686-pc-windows-msvc")
    set(TARGET_NAME "tip_x86")
endif()

# cargo writes to target/<triple>/<profile> with an explicit --target, and to
# target/<profile> for the host toolchain.
set(RUST_LIB_CANDIDATES
    "${RUST_TARGET_DIR}/${RUST_TRIPLE}/${RUST_PROFILE}/sinhala_engine.lib"
    "${RUST_TARGET_DIR}/${RUST_PROFILE}/sinhala_engine.lib")

set(RUST_ENGINE_LIB "")
foreach(candidate IN LISTS RUST_LIB_CANDIDATES)
    if(EXISTS "${candidate}")
        set(RUST_ENGINE_LIB "${candidate}")
        break()
    endif()
endforeach()

if(NOT RUST_ENGINE_LIB)
    message(FATAL_ERROR
        "sinhala_engine.lib not found. Build it first:\n"
        "  cargo build --release -p sinhala-engine --target ${RUST_TRIPLE}")
endif()

message(STATUS "Linking engine: ${RUST_ENGINE_LIB}")

add_library(${TARGET_NAME} SHARED
    src/dllmain.cpp
    src/text_service.cpp
    src/tsf.def)

set_target_properties(${TARGET_NAME} PROPERTIES
    PREFIX ""
    OUTPUT_NAME "${TARGET_NAME}")

target_compile_definitions(${TARGET_NAME} PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0601)

target_include_directories(${TARGET_NAME} PRIVATE src)

# msctf/uuid supply the TSF interfaces and the CTF coclass ids; the rest is what
# the Rust standard library expects from a static link on Windows.
target_link_libraries(${TARGET_NAME} PRIVATE
    "${RUST_ENGINE_LIB}"
    msctf
    uuid
    ole32
    oleaut32
    advapi32
    user32
    shell32
    bcrypt
    userenv
    ws2_32
    ntdll)
