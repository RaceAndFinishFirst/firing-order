cmake_minimum_required(VERSION 3.15)
project(firing-order VERSION 1.2.0 LANGUAGES CXX)

# The simulation needs optimisation to keep up with live audio.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Let the Windows program run without the Visual C++ runtime installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(firing-order firing-order.cpp)
target_compile_features(firing-order PRIVATE cxx_std_17)
set_target_properties(firing-order PROPERTIES CXX_EXTENSIONS OFF)

if(MSVC)
  target_compile_options(firing-order PRIVATE /utf-8 /EHsc /W3)
  target_compile_definitions(firing-order PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(firing-order PRIVATE -Wall -Wextra)
endif()

if(WIN32)
  target_link_libraries(firing-order PRIVATE winmm user32)
  if(MINGW)
    target_link_options(firing-order PRIVATE -static)
  endif()
elseif(APPLE)
  target_link_libraries(firing-order PRIVATE "-framework AudioToolbox")
else()
  find_package(Threads REQUIRED)
  target_link_libraries(firing-order PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
endif()

enable_testing()
add_test(NAME all_engines COMMAND firing-order --test)

option(FIRING_ORDER_REQUIRE_PYTHON_TESTS "Require Python regression tests" OFF)
if(FIRING_ORDER_REQUIRE_PYTHON_TESTS)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
else()
  find_package(Python3 COMPONENTS Interpreter QUIET)
endif()
if(Python3_Interpreter_FOUND)
  add_test(NAME cli_regressions COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.py" "$<TARGET_FILE:firing-order>")
  add_test(NAME dashboard_model COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dashboard_model.py" "$<TARGET_FILE:firing-order>")
endif()
# Test each shipped profile without a display or physical audio device.
file(GLOB MIATA_PROFILES "${CMAKE_CURRENT_SOURCE_DIR}/profiles/*.ini")
foreach(PROFILE IN LISTS MIATA_PROFILES)
  get_filename_component(PROFILE_NAME "${PROFILE}" NAME_WE)
  add_test(NAME "profile_${PROFILE_NAME}" COMMAND firing-order --profile "${PROFILE}" --test 23)
endforeach()
