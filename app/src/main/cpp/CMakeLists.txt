cmake_minimum_required(VERSION 3.21)
project(md3 C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_link_options("-Wl,-z,max-page-size=16384")      # phones with 16 KB memory pages
set(BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)
set(ENABLE_PLAYLIST OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(ENABLE_SYSTEM_PROJECTM_EVAL OFF CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../../../projectm projectm)

add_library(md3 SHARED engine.cpp beat.cpp breed.cpp jni.cpp)
target_compile_options(md3 PRIVATE -O2 -ffast-math)
target_link_libraries(md3 PRIVATE libprojectM::projectM EGL GLESv3 android log)
