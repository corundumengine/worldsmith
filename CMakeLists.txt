cmake_minimum_required(VERSION 3.28)
project(
  Worldsmith
  VERSION 0.1.0
  LANGUAGES CXX OBJCXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)

FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.12.0
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE)
FetchContent_MakeAvailable(imgui)

FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

FetchContent_Declare(sokol
    GIT_REPOSITORY https://github.com/floooh/sokol.git
    GIT_TAG        ae0bc31daad8a60457cad4b5dae9223f237b2e34
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE)
FetchContent_MakeAvailable(sokol)

FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE)
FetchContent_MakeAvailable(stb)

set(WARN_FLAGS -Wall -Wextra -Wpedantic)

# ImGui core sources
add_library(worldsmith_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    src/simgui_impl.cpp
    src/sokol_impl.cpp
    src/stb_image_impl.cpp
)
target_include_directories(worldsmith_imgui
    PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
        ${sokol_SOURCE_DIR}
        ${sokol_SOURCE_DIR}/util
        ${stb_SOURCE_DIR}
)
target_compile_definitions(worldsmith_imgui PUBLIC SOKOL_IMGUI_NO_SOKOL_APP)
target_link_libraries(worldsmith_imgui PUBLIC glfw)
target_compile_options(worldsmith_imgui PRIVATE -Wno-all -Wno-extra)

if(APPLE)
    set_source_files_properties(src/simgui_impl.cpp src/sokol_impl.cpp PROPERTIES LANGUAGE OBJCXX)
    target_compile_definitions(worldsmith_imgui PUBLIC SOKOL_METAL)
    target_link_libraries(worldsmith_imgui PRIVATE "-framework Metal" "-framework QuartzCore")
elseif(WIN32)
    target_compile_definitions(worldsmith_imgui PUBLIC SOKOL_D3D11)
else()
    target_compile_definitions(worldsmith_imgui PUBLIC SOKOL_GLCORE)
endif()

# Worldsmith source files
set(WORLDSMITH_SOURCES
    src/main.cpp
    src/tool_app.cpp
    src/tool_texture.cpp
    src/ui_theme.cpp
    src/input.cpp
    src/render_viewport.cpp
    src/render_side_panel.cpp
    src/render_status_bar.cpp
    src/export.cpp
    src/session.cpp
    src/azgaar_reader.cpp
    src/terrain_painter.cpp
    src/world_grid.cpp
)
if(APPLE)
    list(APPEND WORLDSMITH_SOURCES src/tool_app_metal.mm)
endif()

add_executable(worldsmith ${WORLDSMITH_SOURCES})
target_include_directories(worldsmith PRIVATE src)
target_link_libraries(worldsmith PRIVATE worldsmith_imgui nlohmann_json::nlohmann_json)
target_compile_options(worldsmith PRIVATE ${WARN_FLAGS})

# Code Formatting
file(GLOB_RECURSE FORMAT_SOURCES
    "src/*.cpp"
    "src/*.hpp"
    "src/*.mm"
)
add_custom_target(format
    COMMAND clang-format -i ${FORMAT_SOURCES}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Running clang-format on all worldsmith sources"
    VERBATIM
)
