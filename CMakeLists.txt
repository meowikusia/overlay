cmake_minimum_required(VERSION 3.20)
project(overlay LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/imgui/")

set(IMGUI_SOURCES
    "${IMGUI_DIR}/imgui.cpp"
    "${IMGUI_DIR}/imgui_draw.cpp"
    "${IMGUI_DIR}/imgui_tables.cpp"
    "${IMGUI_DIR}/imgui_widgets.cpp"
    "${IMGUI_DIR}/imgui_impl_win32.cpp"
    "${IMGUI_DIR}/imgui_impl_dx11.cpp"
)

add_library(overlay SHARED
    src/dllmain.cpp
    src/hooks.cpp
    src/renderer.cpp
    ${IMGUI_SOURCES}
)

target_include_directories(overlay PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${IMGUI_DIR}"
)

target_link_libraries(overlay PRIVATE
    d3d11
    dxgi
    d3dcompiler
)

target_compile_definitions(overlay PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

set_property(TARGET overlay PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
