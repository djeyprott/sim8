cmake_minimum_required(VERSION 3.21)
project(sim8 CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(SIM8_BUILD_APP "Build the windowed app (GLFW + OpenGL + Dear ImGui, fetched from GitHub)" ON)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8 /wd4324)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
  # Determinism: no fused multiply-add contraction or other value-changing float optimisations
  add_compile_options(/fp:precise)
else()
  add_compile_options(-Wall -Wextra -ffp-contract=off)
endif()

find_package(Threads REQUIRED)

# The technology table (data/technologies.txt) is compiled in as bytes, so the game needs no data folder.
set(SIM8_TECH_DATA ${CMAKE_CURRENT_SOURCE_DIR}/data/technologies.txt)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SIM8_TECH_DATA})
file(READ ${SIM8_TECH_DATA} SIM8_TECH_HEX HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," SIM8_TECH_BYTES "${SIM8_TECH_HEX}")
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/tech_data.inc CONTENT "${SIM8_TECH_BYTES}\n")

# --- engine core: everything the simulation needs, no graphics
add_library(sim8_core STATIC
  src/core/jobs.cpp
  src/world/world.cpp
  src/sim/simulation.cpp src/sim/population.cpp src/sim/events.cpp src/sim/stats.cpp src/sim/climate.cpp src/sim/farming.cpp src/sim/language.cpp src/sim/culture.cpp src/sim/names.cpp src/sim/chronicle.cpp src/sim/conflict.cpp src/sim/polity.cpp src/sim/court.cpp src/sim/tech.cpp src/sim/technology.cpp src/sim/war.cpp src/sim/trade.cpp src/sim/slavery.cpp src/sim/mercenaries.cpp src/sim/tribes.cpp src/sim/provinces.cpp
    src/sim/feudal.cpp
    src/sim/serfdom.cpp
    src/sim/epidemics.cpp
    src/sim/faith.cpp)
target_include_directories(sim8_core PUBLIC src PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(sim8_core PUBLIC Threads::Threads)

add_executable(sim8_headless src/tools/headless.cpp)
target_link_libraries(sim8_headless PRIVATE sim8_core)
add_executable(sim8_batch src/tools/batch.cpp)
target_link_libraries(sim8_batch PRIVATE sim8_core)

add_executable(sim8_tests tests/test_main.cpp)
target_link_libraries(sim8_tests PRIVATE sim8_core)

enable_testing()
set(SIM8_TEST_WORLD "" CACHE FILEPATH "World file for the world-dependent tests")
add_test(NAME sim8_tests COMMAND sim8_tests ${SIM8_TEST_WORLD})

# --- the app
if(SIM8_BUILD_APP)
  include(FetchContent)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE)
  FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.93.1-docking
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(glfw imgui)
  find_package(OpenGL REQUIRED)

  add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
  target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
  target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

  add_executable(sim8 WIN32 src/app/main.cpp src/app/map_view.cpp src/app/chronicle_view.cpp)
  target_link_libraries(sim8 PRIVATE sim8_core imgui)
  if(MSVC)
    set_target_properties(sim8 PROPERTIES LINK_FLAGS "/ENTRY:mainCRTStartup")
  endif()
endif()
