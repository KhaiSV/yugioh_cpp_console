cmake_minimum_required(VERSION 3.10)
project(YuGiOhOCG CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include_directories(include)

file(GLOB SOURCES "src/*.cpp")

# Static game library shared by the game and the tests
add_library(ygo_core STATIC ${SOURCES})

if(MSVC)
    target_compile_options(ygo_core PUBLIC /W3 /utf-8)
else()
    target_compile_options(ygo_core PUBLIC -Wall -Wextra)
endif()

add_executable(yugioh_ocg main.cpp)
target_link_libraries(yugioh_ocg ygo_core)

# MinGW: ship a self-contained .exe (no libstdc++-6.dll / libgcc_s_dw2-1.dll needed next to it)
if(MINGW)
    target_link_options(yugioh_ocg PRIVATE -static -static-libgcc -static-libstdc++)
endif()

foreach(t test_summon test_movement test_battle test_chain test_regression test_database test_effects)
    add_executable(${t} ${t}.cpp)
    target_link_libraries(${t} ygo_core)
endforeach()
