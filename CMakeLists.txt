cmake_minimum_required(VERSION 3.21)
project(SteinmanDemo LANGUAGES C CXX)

# BioshockHD.exe is 32-bit x86, and so must be anything it loads.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Build for 32-bit Windows: build.sh on macOS, or -A Win32 with Visual Studio.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: no VC redist dependency inside the game process.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/minhook/CMakeLists.txt")
    message(FATAL_ERROR "Submodules missing. Run:\n  git submodule update --init")
endif()
add_subdirectory(third_party/minhook) # BSD-2-Clause, third_party/minhook/LICENSE.txt

add_library(steinman_demo SHARED
    src/engine.cpp
    src/follow.cpp
    src/input.cpp
    src/loader.cpp
    src/loadsave.cpp
    src/log.cpp
    src/main.cpp
    src/steinman.cpp)
set_target_properties(steinman_demo PROPERTIES OUTPUT_NAME "SteinmanDemo" PREFIX "")
target_link_libraries(steinman_demo PRIVATE minhook shell32)
