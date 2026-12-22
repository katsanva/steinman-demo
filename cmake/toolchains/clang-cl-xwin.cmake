# Cross-build the 32-bit mod on macOS: clang-cl + lld-link from Homebrew (llvm, lld),
# the MSVC CRT and Windows SDK from xwin in ~/.xwin (x86). Used by build.sh.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_VERSION 10.0)
set(CMAKE_SYSTEM_PROCESSOR X86)

set(LLVM_BIN /opt/homebrew/opt/llvm/bin)
set(XWIN $ENV{HOME}/.xwin)

set(CMAKE_C_COMPILER ${LLVM_BIN}/clang-cl)
set(CMAKE_CXX_COMPILER ${LLVM_BIN}/clang-cl)
set(CMAKE_LINKER /opt/homebrew/opt/lld/bin/lld-link)
set(CMAKE_AR ${LLVM_BIN}/llvm-lib)
set(CMAKE_RC_COMPILER ${LLVM_BIN}/llvm-rc)
set(CMAKE_MT ${LLVM_BIN}/llvm-mt)
set(CMAKE_C_COMPILER_TARGET i686-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET i686-pc-windows-msvc)

set(_inc "/imsvc${XWIN}/crt/include /imsvc${XWIN}/sdk/include/ucrt /imsvc${XWIN}/sdk/include/um /imsvc${XWIN}/sdk/include/shared /imsvc${XWIN}/sdk/include/winrt")
set(CMAKE_C_FLAGS_INIT "--target=i686-pc-windows-msvc -fms-compatibility -fms-extensions ${_inc}")
set(CMAKE_CXX_FLAGS_INIT "--target=i686-pc-windows-msvc -fms-compatibility -fms-extensions ${_inc}")
set(CMAKE_RC_FLAGS_INIT "-I${XWIN}/sdk/include/um -I${XWIN}/sdk/include/shared")

set(_lib "/libpath:${XWIN}/crt/lib/x86 /libpath:${XWIN}/sdk/lib/um/x86 /libpath:${XWIN}/sdk/lib/ucrt/x86")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_lib}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_lib}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_lib}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)

# MSVC catches hardware faults in __try under /EHsc; clang-cl only with /EHa.
set(CMAKE_CXX_FLAGS_DEBUG_INIT "/Zi /Ob0 /Od /RTC1 /EHa")
set(CMAKE_CXX_FLAGS_RELEASE_INIT "/O2 /Ob2 /DNDEBUG /EHa")
