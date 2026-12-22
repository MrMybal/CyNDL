# CyNDL as the lighting of Cyveyl, from outside Cyveyl: a render extension, its
# shaders and a demo. Cyveyl is only read. Everything is written to the build
# directory, which must therefore not be inside Cyveyl's folder.
cmake_minimum_required(VERSION 3.24)
project(CyndlCyveyl LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(cyngine "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(CYVEYL_DIR "${cyngine}/Cyveyl" CACHE PATH "Cyveyl sources, read only")
set(CYPRISME_PREFIX "${cyngine}/Cyprism/build/install" CACHE PATH "Installed Cyprisme")
set(CYSOKL_PREFIX "${cyngine}/CySokl/build/install" CACHE PATH "Installed CySokl")
set(CYSKALYR_PREFIX "${cyngine}/CySkalyr/build/install" CACHE PATH "Installed CySkalyr")
list(APPEND CMAKE_PREFIX_PATH "${CYPRISME_PREFIX}" "${CYSOKL_PREFIX}" "${CYSKALYR_PREFIX}")

file(REAL_PATH "${CYVEYL_DIR}" cyveyl_real)
file(REAL_PATH "${CMAKE_BINARY_DIR}" binary_real)
cmake_path(IS_PREFIX cyveyl_real "${binary_real}" NORMALIZE inside)
if(inside)
    message(FATAL_ERROR "Choose a build directory outside ${CYVEYL_DIR}")
endif()

set(CYVEYL_RUNTIME_SLANGC OFF CACHE BOOL "" FORCE)
find_package(Cyprisme 0.8 CONFIG REQUIRED) # its imported targets are only visible from here
add_subdirectory("${CYVEYL_DIR}" cyveyl EXCLUDE_FROM_ALL)
include("${CYVEYL_DIR}/cmake/SlangShaders.cmake")

# One volk for both. Its VolkDeviceTable has more entries when the Win32 platform
# is defined, as Cyveyl does, so a second copy built without it would not match.
add_library(volk::volk INTERFACE IMPORTED GLOBAL)
target_include_directories(volk::volk SYSTEM INTERFACE
    "${CYVEYL_DIR}/third_party/volk" "${CYVEYL_DIR}/third_party/vulkan-headers/include")
target_compile_definitions(volk::volk INTERFACE VK_NO_PROTOTYPES
    $<$<PLATFORM_ID:Windows>:VK_USE_PLATFORM_WIN32_KHR>)
target_link_libraries(volk::volk INTERFACE Cyveyl::Rhi)

set(CYNDL_BUILD_TESTS OFF)
set(CYNDL_BUILD_TOOLS OFF)
add_subdirectory(../.. cyndl EXCLUDE_FROM_ALL)

set(spirv "${CMAKE_CURRENT_BINARY_DIR}/spirv")
set(programs)
foreach(entry Surface Trace Reference Compose)
    cyveyl_compile_slang_shader(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/CyndlLighting.slang"
        ENTRY csCyndl${entry} STAGE compute OUTPUT "${spirv}/csCyndl${entry}.spv"
        INCLUDE_DIRS "${CYVEYL_DIR}/shaders" "${CYPRISME_PREFIX}/share/Cyprisme/shaders"
                     "${CYPRISME_PREFIX}/include/cyprisme/shared")
    list(APPEND programs "${spirv}/csCyndl${entry}.spv")
endforeach()
add_custom_target(cyndl_cyveyl_shaders DEPENDS ${programs})

add_library(cyndl_cyveyl STATIC CyndlLighting.cpp)
add_dependencies(cyndl_cyveyl cyndl_cyveyl_shaders cyveyl_shaders)
target_include_directories(cyndl_cyveyl PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cyndl_cyveyl PUBLIC cyndl::vk Cyveyl::Cyveyl)
target_compile_definitions(cyndl_cyveyl PRIVATE
    CYNDL_CYVEYL_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}" CYNDL_CYVEYL_SPIRV_DIR="${spirv}")

add_executable(cyndl-cyveyl demo.cpp)
target_link_libraries(cyndl-cyveyl PRIVATE cyndl_cyveyl Cyprisme::Cook)
target_compile_definitions(cyndl-cyveyl PRIVATE
    CYVEYL_SHADERS_DIR="${CYVEYL_DIR}/shaders" CYVEYL_SPIRV_DIR="${CMAKE_CURRENT_BINARY_DIR}/cyveyl/shaders"
    CYPRISME_SHADERS_DIR="${CYPRISME_PREFIX}/share/Cyprisme/shaders"
    CYPRISME_SHARED_HEADERS_DIR="${CYPRISME_PREFIX}/include/cyprisme/shared")
