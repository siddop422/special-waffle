cmake_minimum_required(VERSION 3.22)
project(PlaneCrashSurvivalAndroid LANGUAGES C CXX)

set(SDL_SHARED ON CACHE BOOL "Build SDL2 shared library" FORCE)
set(SDL_STATIC OFF CACHE BOOL "Do not build SDL2 static library" FORCE)
set(SDL_TEST OFF CACHE BOOL "Do not build SDL2 tests" FORCE)
set(SDL_TESTS OFF CACHE BOOL "Do not build SDL2 tests" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "Do not install SDL2" FORCE)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/SDL/CMakeLists.txt")
    message(FATAL_ERROR "SDL2 checkout missing. Clone SDL into the repository root as SDL/ before configuring.")
endif()
add_subdirectory(SDL EXCLUDE_FROM_ALL)

add_library(main SHARED android/app/src/main/cpp/main_mobile.cpp)
target_compile_features(main PRIVATE cxx_std_17)
target_include_directories(main PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/SDL/include")
target_compile_options(main PRIVATE -fexceptions -frtti -Wno-unused-parameter -Wno-unused-variable)

find_library(android-lib android REQUIRED)
find_library(log-lib log REQUIRED)
find_library(gles1-lib GLESv1_CM REQUIRED)
target_link_libraries(main PRIVATE SDL2 ${gles1-lib} ${android-lib} ${log-lib})
set_target_properties(main PROPERTIES OUTPUT_NAME "main")
