cmake_minimum_required(VERSION 3.22)
project(Runeal VERSION 0.1.0 LANGUAGES CXX)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
option(RUNEAL_AUDIO "Enable native audio playback when available" ON)
option(RUNEAL_WINDOW "Enable GLFW windows in addition to offscreen Vulkan" ON)
option(RUNEAL_EXAMPLES "Build the bundled worlds" ${PROJECT_IS_TOP_LEVEL})
option(RUNEAL_TESTS "Build tests" ${PROJECT_IS_TOP_LEVEL})
option(RUNEAL_FETCH_DEPS "Download missing GLM / GLFW dependencies" ON)
option(RUNEAL_GPU_TESTS "Register tests that require a Vulkan device" OFF)
option(RUNEAL_EMBREE "Build the Embree 4 path tracing reference backend" OFF)
option(RUNEAL_OIDN "Enable Intel Open Image Denoise 2 for film development" OFF)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Vulkan REQUIRED)
find_package(Threads REQUIRED)
find_program(RUNEAL_GLSLC NAMES glslc HINTS "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/Bin" REQUIRED)
include(FetchContent)
find_package(glm CONFIG QUIET)
if(NOT TARGET glm::glm AND RUNEAL_FETCH_DEPS)
    FetchContent_Declare(glm
        URL https://codeload.github.com/g-truc/glm/tar.gz/refs/tags/1.0.1
        URL_HASH SHA256=9f3174561fd26904b23f0db5e560971cbf9b3cbda0b280f04d5c379d03bf234c)
    set(GLM_BUILD_LIBRARY OFF CACHE BOOL "Build GLM as a library")
    FetchContent_MakeAvailable(glm)
endif()
if(NOT TARGET glm::glm)
    message(FATAL_ERROR "Install GLM or enable RUNEAL_FETCH_DEPS")
endif()
if(RUNEAL_WINDOW)
    find_package(glfw3 3.3 CONFIG QUIET)
    if(NOT TARGET glfw AND RUNEAL_FETCH_DEPS)
        set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(glfw
            URL https://codeload.github.com/glfw/glfw/tar.gz/refs/tags/3.4
            URL_HASH SHA256=c038d34200234d071fae9345bc455e4a8f2f544ab60150765d7704e08f3dac01)
        FetchContent_MakeAvailable(glfw)
    endif()
    if(NOT TARGET glfw)
        message(FATAL_ERROR "Install GLFW or configure with -DRUNEAL_WINDOW=OFF")
    endif()
endif()

# Embed the compiled SPIR-V. No shader files are required in the working directory.
set(shader_dir ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set(gen_dir ${CMAKE_CURRENT_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${gen_dir})
set(shader_headers)
foreach(shader mesh.vert clip.vert mask.vert mask_clip.vert shadow.vert shadow.frag mesh.frag early.frag smooth.frag mask.frag fullscreen.vert sky.frag
               composite.frag temporal.frag bloom.frag film.frag canvas.vert canvas.frag trace.comp
               develop.frag scatter.frag atmosphere.frag weather.comp sky_resolve.comp
               spectrum.comp caustics.comp solar_blur.comp wave_probes.comp)
    string(REPLACE "." "_" symbol "${shader}")
    set(out "${gen_dir}/${symbol}.hpp")
    add_custom_command(OUTPUT "${out}"
        BYPRODUCTS "${out}.spv"
        COMMAND ${RUNEAL_GLSLC} --target-env=vulkan1.3 -O -I${shader_dir} -MD -MF ${out}.d
                -MT ${out} ${shader_dir}/${shader} -o ${out}.spv
        COMMAND ${CMAKE_COMMAND} -DINPUT=${out}.spv -DOUTPUT=${out} -DNAME=${symbol}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedSpirv.cmake
        DEPFILE ${out}.d
        DEPENDS ${shader_dir}/${shader} cmake/EmbedSpirv.cmake
        VERBATIM)
    list(APPEND shader_headers ${out})
endforeach()

add_library(runeal STATIC
    src/audio.cpp src/canvas.cpp src/glyph.cpp src/camera.cpp src/scene.cpp src/geometry.cpp src/sculpt.cpp src/terrain.cpp src/gltf.cpp src/glb.cpp src/image.cpp src/lighting.cpp
    src/visibility.cpp src/view_regions.cpp src/physics.cpp src/spatial.cpp src/exr.cpp src/runtime.cpp src/vulkan/context.cpp src/vulkan/resources.cpp
    src/trace/shared.cpp src/trace/reference.cpp src/trace/film.cpp src/vulkan/develop.cpp src/vulkan/sky_bake.cpp
    src/vulkan/ray_scene.cpp src/vulkan/waves.cpp src/vulkan/tracer.cpp src/vulkan/renderer.cpp ${shader_headers})
add_library(Runeal::runeal ALIAS runeal)
target_compile_features(runeal PUBLIC cxx_std_20)
target_include_directories(runeal PUBLIC include PRIVATE src ${gen_dir})
target_include_directories(runeal SYSTEM PRIVATE third_party)
target_link_libraries(runeal PUBLIC glm::glm PRIVATE Vulkan::Vulkan Threads::Threads)
target_compile_definitions(runeal PUBLIC GLM_FORCE_RADIANS GLM_FORCE_DEPTH_ZERO_TO_ONE
    PRIVATE RUNEAL_WINDOW=$<BOOL:${RUNEAL_WINDOW}> NOMINMAX)
if(RUNEAL_EMBREE)
    find_package(embree 4 CONFIG REQUIRED)
    target_link_libraries(runeal PRIVATE embree)
    target_compile_definitions(runeal PRIVATE RUNEAL_EMBREE=1)
endif()
if(RUNEAL_OIDN)
    find_package(OpenImageDenoise 2 CONFIG REQUIRED)
    target_link_libraries(runeal PRIVATE OpenImageDenoise)
    target_compile_definitions(runeal PRIVATE RUNEAL_OIDN=1)
endif()
if(RUNEAL_WINDOW)
    target_link_libraries(runeal PRIVATE glfw)
endif()
if(RUNEAL_AUDIO)
    if(WIN32)
        target_link_libraries(runeal PRIVATE ole32)
    elseif(APPLE)
        target_link_libraries(runeal PRIVATE "-framework AudioToolbox")
    elseif(UNIX)
        find_package(ALSA QUIET)
        if(ALSA_FOUND)
            target_compile_definitions(runeal PRIVATE SAUDIO_USE_ALSA)
            target_link_libraries(runeal PRIVATE ALSA::ALSA)
        else()
            message(STATUS "ALSA not found. Only offline audio mixing is enabled.")
            set(RUNEAL_AUDIO OFF)
        endif()
    else()
        set(RUNEAL_AUDIO OFF)
    endif()
endif()
target_compile_definitions(runeal PRIVATE RUNEAL_AUDIO=$<BOOL:${RUNEAL_AUDIO}>)

if(MSVC)
    target_compile_options(runeal PRIVATE /W4 /utf-8 /permissive-)
else()
    target_compile_options(runeal PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
endif()

if(RUNEAL_EXAMPLES)
    add_subdirectory(examples)
endif()
if(RUNEAL_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
