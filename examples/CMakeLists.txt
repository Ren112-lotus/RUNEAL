if(MSVC)
    add_compile_options(/utf-8)
endif()

add_executable(runeal_orbit orbit/main.cpp)
target_link_libraries(runeal_orbit PRIVATE Runeal::runeal)

set(font "${CMAKE_CURRENT_BINARY_DIR}/mincho.hpp")
set(assets "${CMAKE_CURRENT_SOURCE_DIR}/valley/fonts")
add_custom_command(OUTPUT "${font}"
    COMMAND ${CMAKE_COMMAND} -DINPUT=${assets}/HanagasumiMincho.ttf -DOUTPUT=${font}
            -DCHARACTERS=${assets}/characters.txt -P ${CMAKE_CURRENT_SOURCE_DIR}/../cmake/EmbedFont.cmake
    DEPENDS ${assets}/HanagasumiMincho.ttf ${assets}/characters.txt ../cmake/EmbedFont.cmake
    VERBATIM)

set(meshopt "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/meshoptimizer")
add_library(runeal_world STATIC "${font}" valley/hud.cpp valley/world.cpp valley/film.cpp valley/soundscape.cpp valley/architecture.cpp valley/lantern.cpp valley/roof.cpp valley/landscape.cpp
    valley/layers.cpp valley/detail.cpp valley/cache.cpp
    ${meshopt}/allocator.cpp ${meshopt}/simplifier.cpp ${meshopt}/vcacheoptimizer.cpp ${meshopt}/vfetchoptimizer.cpp
    valley/alpine.cpp valley/geology.cpp valley/joinery.cpp valley/shoji.cpp valley/botany.cpp valley/forest.cpp valley/foliage.cpp
    valley/nymphaea.cpp valley/groundcover.cpp valley/wildflowers.cpp
    valley/meadow.cpp valley/vegetation.cpp valley/wildlife.cpp valley/swallow.cpp valley/journey.cpp)
target_link_libraries(runeal_world PUBLIC Runeal::runeal)
target_include_directories(runeal_world PUBLIC valley PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${meshopt} ${CMAKE_CURRENT_SOURCE_DIR}/../src)
add_executable(runeal_valley valley/main.cpp)
target_link_libraries(runeal_valley PRIVATE runeal_world)

add_executable(runeal_bake_manta EXCLUDE_FROM_ALL tide/make_manta.cpp)
target_link_libraries(runeal_bake_manta PRIVATE Runeal::runeal)

add_executable(runeal_photo photo/main.cpp)
target_link_libraries(runeal_photo PRIVATE runeal_world)
