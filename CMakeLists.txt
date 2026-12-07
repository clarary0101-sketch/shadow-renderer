cmake_minimum_required(VERSION 3.16)
project(shadow_renderer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ---- core engine (platform-independent) ----
add_library(shadow_core STATIC
    src/core/gl_core.cpp
    src/core/shader.cpp
    src/core/mesh.cpp
    src/core/camera.cpp
    src/core/shadow_renderer.cpp
    src/voxel/world.cpp
    src/voxel/greedy_mesher.cpp
)
target_include_directories(shadow_core PUBLIC src third_party/khronos)

if(MSVC)
    target_compile_options(shadow_core PRIVATE /W3 /O2)
else()
    target_compile_options(shadow_core PRIVATE -Wall -Wextra -O2)
endif()

# ---- demo executable (not on macOS: no EGL/WGL dev there) ----
if(WIN32)
    add_executable(shadow_demo
        src/demo/main.cpp
        src/host/win32_host.cpp
    )
    target_link_libraries(shadow_demo PRIVATE user32 gdi32 opengl32)
elseif(APPLE)
    message(STATUS "macOS: building core + tests only (no EGL host available)")
else()
    add_executable(shadow_demo
        src/demo/main.cpp
        src/host/egl_host.cpp
    )
    target_link_libraries(shadow_demo PRIVATE EGL X11)
endif()
if(TARGET shadow_demo)
    target_link_libraries(shadow_demo PRIVATE shadow_core)
endif()

# ---- tests ----
add_executable(test_mesher src/tests/test_mesher.cpp)
target_link_libraries(test_mesher PRIVATE shadow_core)
enable_testing()
add_test(NAME mesher COMMAND test_mesher)
