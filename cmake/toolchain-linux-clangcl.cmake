# Cross-compiles the Windows DLL from Linux with clang-cl + lld-link, against a Windows SDK/CRT
# sysroot made by tools/setup-linux-toolchain.sh. Adapted from the toolchain file in
# alandtse/CommonLibVR (GPL-3.0-or-later).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

find_program(CMAKE_C_COMPILER   NAMES clang-cl-20 clang-cl-21 clang-cl-19 clang-cl REQUIRED)
find_program(CMAKE_CXX_COMPILER NAMES clang-cl-20 clang-cl-21 clang-cl-19 clang-cl REQUIRED)
find_program(CMAKE_LINKER       NAMES lld-link-20 lld-link-21 lld-link-19 lld-link REQUIRED)
find_program(CMAKE_AR           NAMES llvm-lib-20 llvm-lib-21 llvm-lib-19 llvm-lib REQUIRED)
find_program(CMAKE_RC_COMPILER  NAMES llvm-rc-20 llvm-rc-21 llvm-rc-19 llvm-rc)
find_program(CMAKE_MT           NAMES llvm-mt-20 llvm-mt-21 llvm-mt-19 llvm-mt)

if(DEFINED ENV{XWIN_SYSROOT})
	set(_sysroot "$ENV{XWIN_SYSROOT}")
else()
	set(_sysroot "/opt/xwin")
endif()

set(_flags "--target=x86_64-pc-windows-msvc /winsysroot${_sysroot}")

# The file is read several times per configure; the guards stop the flags piling up.
if(NOT CMAKE_CXX_FLAGS MATCHES "winsysroot")
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} ${_flags}" CACHE STRING "" FORCE)
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${_flags} /EHsc" CACHE STRING "" FORCE)
	set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /winsysroot:${_sysroot}" CACHE STRING "" FORCE)
	set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} /winsysroot:${_sysroot}" CACHE STRING "" FORCE)
endif()
if(NOT CMAKE_RC_FLAGS MATCHES "winsysroot")
	set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} ${_flags}" CACHE STRING "" FORCE)
endif()

# Only a release CRT is staged in the sysroot.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)
