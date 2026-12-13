cmake_minimum_required(VERSION 3.22)
project(Blokaroka LANGUAGES CXX)

# Box2D uses the static MSVC runtime. Choose the same default for the game
# so both sides of the library boundary use the same allocator.
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
add_subdirectory(extern/box2d)

# Keep the executable in the top-level build directory for the VS Code
# launch configurations and the Microsoft Store packaging script.
add_executable(Blokaroka WIN32
    src/Blokaroka.cpp
    src/Blok.cpp
    src/GameState.cpp
    src/Physics.cpp
    src/Renderer.cpp
    src/resource.rc
)
target_link_libraries(Blokaroka PRIVATE box2d)
if(MSVC)
    target_compile_options(Blokaroka PRIVATE $<$<CONFIG:Release>:/fp:fast>)
    target_link_options(Blokaroka PRIVATE /ENTRY:WinMainCRTStartup)
endif()
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT Blokaroka)

add_custom_target(build_release
    COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --config Release --target Blokaroka
    COMMENT "Building the release version of Blokaroka"
)
