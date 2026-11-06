cmake_minimum_required(VERSION 3.20)
project(ArcticDrainRegression LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
add_library(DrainFixture SHARED "${REPO}/tests/ModuleQuiescenceFixture.cpp"
    "${REPO}/src/runtime/ModuleQuiescence.cpp")
target_include_directories(DrainFixture PRIVATE "${REPO}")
target_compile_definitions(DrainFixture PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
add_executable(DrainTests "${REPO}/tests/ModuleQuiescenceTests.cpp")
target_include_directories(DrainTests PRIVATE "${REPO}")
enable_testing()
add_test(NAME DrainRegression COMMAND DrainTests $<TARGET_FILE:DrainFixture>)
add_library(WorkerExitFixture SHARED "${REPO}/tests/WorkerExitFixture.cpp"
    "${REPO}/src/runtime/DllMain.cpp")
target_include_directories(WorkerExitFixture PRIVATE "${REPO}")
add_executable(WorkerExitTests "${REPO}/tests/WorkerExitTests.cpp")
# DllMain accepts this harmless local test host by its basename.
set_target_properties(WorkerExitTests PROPERTIES OUTPUT_NAME cs2)
add_test(NAME WorkerExitRegression COMMAND WorkerExitTests $<TARGET_FILE:WorkerExitFixture>)
set_tests_properties(DrainRegression WorkerExitRegression PROPERTIES TIMEOUT 20)
add_executable(GsiConfigTests "${REPO}/tests/GsiConfigTests.cpp")
target_include_directories(GsiConfigTests PRIVATE "${REPO}")
add_test(NAME GsiConfigRegression COMMAND GsiConfigTests)

# Separate opt-in diagnostic DLL; never replaces the normal runtime build.
option(ARCTIC_BUILD_PRESENT_PROBE "Build a forwarding-only Present diagnostic DLL" OFF)
if(ARCTIC_BUILD_PRESENT_PROBE)
    enable_language(C)
    add_subdirectory("${REPO}/third_party/minhook" minhook)
    add_library(ArcticPresentProbe SHARED "${REPO}/tests/PresentOnlyProbe.cpp"
        "${REPO}/tests/PresentOnlyProbe.def" "${REPO}/src/runtime/DllMain.cpp"
        "${REPO}/src/runtime/ModuleQuiescence.cpp")
    target_include_directories(ArcticPresentProbe PRIVATE "${REPO}")
    target_compile_definitions(ArcticPresentProbe PRIVATE NOMINMAX)
    target_link_libraries(ArcticPresentProbe PRIVATE minhook d3d11 dxgi user32)
endif()
