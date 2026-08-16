################################################################
# External libraries
################################################################
find_package(HDF5 REQUIRED)
# CMake >=3.30 (CMP0167) defaults find_package(Boost) to config mode, which
# needs BoostConfig.cmake (Boost >=1.70). The manylinux image's boost-devel is
# 1.66 (no config files), so force the classic FindBoost module to locate it.
# Windows conda/vcpkg Boost ships BoostConfig.cmake, so keep config mode there.
if (POLICY CMP0167 AND NOT WIN32)
    cmake_policy(SET CMP0167 OLD)
endif ()
find_package(Boost REQUIRED COMPONENTS filesystem program_options fiber context)
find_package(TBB REQUIRED)

# The remote endpoint runs Boost.Asio, whose optional TLS 1.3 channel is backed
# by OpenSSL. Asio itself is header-only inside the Boost above.
find_package(OpenSSL REQUIRED)

################################################################
# Bundled libraries
################################################################
rise_add_lib_subdirectory(${CMAKE_SOURCE_DIR}/lib/fmt BINARY_DIR ${CMAKE_BINARY_DIR}/lib/fmt)
rise_add_lib_subdirectory(${CMAKE_SOURCE_DIR}/lib/spdlog BINARY_DIR ${CMAKE_BINARY_DIR}/lib/spdlog)
rise_add_lib_subdirectory(${CMAKE_SOURCE_DIR}/lib/hosek-wilkie BINARY_DIR ${CMAKE_BINARY_DIR}/lib/hosek-wilkie)

set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "Disable zstd programs" FORCE)
set(ZSTD_BUILD_TESTS OFF CACHE BOOL "Disable zstd tests" FORCE)
set(ZSTD_BUILD_SHARED OFF CACHE BOOL "Disable zstd shared library" FORCE)
set(ZSTD_BUILD_STATIC ON CACHE BOOL "Enable zstd static library" FORCE)
set(ZSTD_LEGACY_SUPPORT OFF CACHE BOOL "Disable zstd legacy support" FORCE)
rise_add_lib_subdirectory(${CMAKE_SOURCE_DIR}/lib/zstd/build/cmake BINARY_DIR ${CMAKE_BINARY_DIR}/lib/zstd)

if (uppercase_CMAKE_BUILD_TYPE STREQUAL "DEBUG" AND NOT WIN32)
    rise_add_lib_subdirectory(${CMAKE_SOURCE_DIR}/lib/backward-cpp BINARY_DIR ${CMAKE_BINARY_DIR}/lib/backward-cpp)
endif ()

################################################################
# AV1 video codec for the remote endpoint
################################################################
set(_rise_prev_shared_libs ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build SVT-AV1 static" FORCE)
set(BUILD_APPS OFF CACHE BOOL "Skip the SVT-AV1 encoder app" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "Skip the SVT-AV1 tests" FORCE)
set(LOG_QUIET ON CACHE BOOL "Silence the SVT-AV1 encoder logging" FORCE)
rise_add_lib_subdirectory(${CMAKE_SOURCE_DIR}/lib/svt-av1 BINARY_DIR ${CMAKE_BINARY_DIR}/lib/svt-av1)
set(BUILD_SHARED_LIBS ${_rise_prev_shared_libs} CACHE BOOL "Restore the project setting" FORCE)

# dav1d builds with meson, so it is an external project rather than a subdirectory.
find_program(RISE_MESON_EXECUTABLE meson REQUIRED)
find_program(RISE_NINJA_EXECUTABLE ninja REQUIRED)
include(ExternalProject)
set(RISE_DAV1D_PREFIX ${CMAKE_BINARY_DIR}/lib/dav1d)
set(RISE_DAV1D_LIBRARY ${RISE_DAV1D_PREFIX}/lib/libdav1d.a)
ExternalProject_Add(dav1d_external
        SOURCE_DIR ${CMAKE_SOURCE_DIR}/lib/dav1d
        PREFIX ${RISE_DAV1D_PREFIX}
        CONFIGURE_COMMAND ${RISE_MESON_EXECUTABLE} setup <BINARY_DIR> <SOURCE_DIR>
        --prefix=${RISE_DAV1D_PREFIX} --libdir=lib --default-library=static
        --buildtype=release -Denable_tools=false -Denable_tests=false
        BUILD_COMMAND ${RISE_NINJA_EXECUTABLE} -C <BINARY_DIR>
        INSTALL_COMMAND ${RISE_NINJA_EXECUTABLE} -C <BINARY_DIR> install
        BUILD_BYPRODUCTS ${RISE_DAV1D_LIBRARY})

# CMake checks that the include directories of an imported target exist while it configures,
# and this one is only filled later, when dav1d_external installs at build time. Creating it
# empty here lets the configure pass, and add_dependencies below orders the build.
file(MAKE_DIRECTORY ${RISE_DAV1D_PREFIX}/include)
add_library(dav1d STATIC IMPORTED GLOBAL)
add_dependencies(dav1d dav1d_external)
set_target_properties(dav1d PROPERTIES IMPORTED_LOCATION ${RISE_DAV1D_LIBRARY})
target_include_directories(dav1d INTERFACE ${RISE_DAV1D_PREFIX}/include)

################################################################
# Python
################################################################
find_package(Python COMPONENTS Interpreter Development.Module REQUIRED)

if (RISE_ORIGIN_BUILD_CORE)
    rise_add_lib_subdirectory(${CMAKE_SOURCE_DIR}/lib/nanobind BINARY_DIR ${CMAKE_BINARY_DIR}/lib/nanobind)
endif ()

################################################################
# CUDA
################################################################
if (RISE_ORIGIN_BACKEND STREQUAL "cuda")
    # Minimum sm_70 required (32KB parameter size)
    message(STATUS "Using CUDA architectures: ${CMAKE_CUDA_ARCHITECTURES}")

    find_package(CUDAToolkit REQUIRED)
    if (CUDAToolkit_VERSION VERSION_LESS "12.2")
        message(FATAL_ERROR "Minimum CUDA version required is 12.2, found ${CUDAToolkit_VERSION}")
    endif ()
    message(STATUS "Found CUDA ${CUDAToolkit_VERSION}")

    set(CMAKE_CUDA_SEPARABLE_COMPILATION ON)
endif ()

################################################################
# VR: OpenXR loader (vendored) + Vulkan graphics binding
################################################################
if (RISE_ORIGIN_BUILD_CORE_WITH_VR)
    find_package(Vulkan REQUIRED)
    message(STATUS "Found Vulkan: ${Vulkan_LIBRARY}")
    rise_add_lib_subdirectory(${CMAKE_SOURCE_DIR}/lib/openxr BINARY_DIR ${CMAKE_BINARY_DIR}/lib/openxr)
    rise_add_lib_subdirectory(${CMAKE_SOURCE_DIR}/lib/imgui BINARY_DIR ${CMAKE_BINARY_DIR}/lib/imgui)
endif ()
