cmake_minimum_required(VERSION 3.22)
project(Blokaroka VERSION 1.3.3 LANGUAGES CXX)

# Box2D uses the static MSVC runtime. Choose the same default for the game
# so both sides of the library boundary use the same allocator.
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
add_subdirectory(extern/box2d)

# Keep the executable in the top-level build directory for the VS Code
# launch configurations and the Microsoft Store packaging script.
add_library(blokaroka_engine STATIC
    src/Blok.cpp
    src/GameState.cpp
    src/Physics.cpp
    src/Renderer.cpp
    src/MonitorLayout.cpp
    src/TrainCar.cpp
    src/TrainFeed.cpp
    src/TrainSignal.cpp
    src/TrainArt.cpp
    src/TrainVisit.cpp
)
target_compile_features(blokaroka_engine PUBLIC cxx_std_17)
target_link_libraries(blokaroka_engine PUBLIC box2d PRIVATE windowsapp winhttp bcrypt)
if(MSVC)
    # Check floating-point JSON values before converting them to integers.
    set_source_files_properties(src/TrainFeed.cpp PROPERTIES COMPILE_OPTIONS "/fp:precise")
endif()
add_executable(Blokaroka WIN32 src/Blokaroka.cpp src/app.manifest src/resource.rc)
target_link_libraries(Blokaroka PRIVATE blokaroka_engine)
target_compile_features(Blokaroka PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(blokaroka_engine PRIVATE $<$<CONFIG:Release>:/fp:fast>)
    target_compile_options(Blokaroka PRIVATE $<$<CONFIG:Release>:/fp:fast>)
    target_link_options(Blokaroka PRIVATE /ENTRY:WinMainCRTStartup)
endif()

include(CTest)
if(BUILD_TESTING)
    # Run explicitly. Timing varies by machine and is never a test assertion.
    add_executable(render_benchmark EXCLUDE_FROM_ALL tests/render_benchmark.cpp src/app.manifest)
    target_link_libraries(render_benchmark PRIVATE blokaroka_engine)
    add_executable(train_visit_test tests/train_visit_test.cpp src/app.manifest src/resource.rc)
    target_link_libraries(train_visit_test PRIVATE blokaroka_engine windowsapp)
    add_test(NAME train_visit COMMAND train_visit_test)
    add_test(NAME train_pickup COMMAND train_visit_test --desktop)
    add_test(NAME train_practice COMMAND train_visit_test --ship-offline)
    set_tests_properties(train_practice PROPERTIES ENVIRONMENT "BLOKAROKA_TRAIN=offline")
    # Both private desktop tests round-trip the same temporary save file.
    set_tests_properties(train_pickup train_practice PROPERTIES
        RESOURCE_LOCK train_save SKIP_RETURN_CODE 77 TIMEOUT 30)
    add_executable(train_car_test tests/train_car_test.cpp)
    target_link_libraries(train_car_test PRIVATE blokaroka_engine)
    add_test(NAME train_car COMMAND train_car_test
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/cars")
    add_executable(monitor_layout_test tests/monitor_layout_test.cpp)
    target_link_libraries(monitor_layout_test PRIVATE blokaroka_engine)
    add_test(NAME monitor_layout COMMAND monitor_layout_test)
    add_executable(desktop_scene_test tests/desktop_scene_test.cpp)
    target_link_libraries(desktop_scene_test PRIVATE blokaroka_engine)
    add_test(NAME desktop_scene COMMAND desktop_scene_test)
    add_executable(desktop_input_test tests/desktop_input_test.cpp src/app.manifest src/resource.rc)
    target_link_libraries(desktop_input_test PRIVATE blokaroka_engine)
    add_test(NAME desktop_input COMMAND desktop_input_test)
    set_tests_properties(desktop_input PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
endif()
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT Blokaroka)

add_custom_target(build_release
    COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --config Release --target Blokaroka
    COMMENT "Building the release version of Blokaroka"
)
