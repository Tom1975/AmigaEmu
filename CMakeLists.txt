cmake_minimum_required(VERSION 3.16)

# CMake 4 rejects projects asking for less than 3.5, as the openal-soft submodule does
set (CMAKE_POLICY_VERSION_MINIMUM 3.5)

# Nom du projet
project(AmigaCore)

# Here and not only in Tests : ctest works from the root of the build directory
enable_testing()

# Default of the targets that do not ask for a version (Apple Clang would use C++98)
if(NOT DEFINED CMAKE_CXX_STANDARD)
  set (CMAKE_CXX_STANDARD 17)
endif()

#no config util
set ( ALSOFT_NO_CONFIG_UTIL ON CACHE BOOL "" FORCE)
set ( ALSOFT_EXAMPLES OFF CACHE BOOL "" FORCE)
set ( ALSOFT_TESTS OFF CACHE BOOL "" FORCE)
set ( ALSOFT_UTILS OFF CACHE BOOL "" FORCE)
set ( ALSOFT_CONFIG OFF CACHE BOOL "" FORCE)
set ( ALSOFT_INSTALL OFF CACHE BOOL "" FORCE)
set ( ALSOFT_HRTF_DEFS OFF CACHE BOOL "" FORCE)
set ( ALSOFT_AMBDEC_PRESETS OFF CACHE BOOL "" FORCE   )

set (gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set (CMAKE_INSTALL_PREFIX ${AmigaCore_BINARY_DIR}/Install)
set (SKIP_INSTALL_ALL ON)

add_subdirectory(Sources)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # Old googletest snapshot builds with -Werror : newer GCC emits new warnings
  add_compile_options(-Wno-error=maybe-uninitialized)
endif()
add_subdirectory(googletest)
add_subdirectory(Tests)
add_subdirectory(openal-soft)

# SDL3 (window, input, file dialogs), built static from the submodule
set ( SDL_SHARED OFF CACHE BOOL "" FORCE)
set ( SDL_STATIC ON CACHE BOOL "" FORCE)
set ( SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set ( SDL_TESTS OFF CACHE BOOL "" FORCE)
set ( SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set ( SDL_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(SDL)

add_subdirectory(AmigaEmu)
