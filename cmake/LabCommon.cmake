# Shared settings for all labs. Included from the root and usable standalone.
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Debug)
endif()

# Interface target carrying the warning/debug flags every lab links against.
add_library(lab_common INTERFACE)
target_compile_options(lab_common INTERFACE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
target_compile_options(lab_common INTERFACE
  $<$<CONFIG:Debug>:-g;-O0>
  $<$<CONFIG:Release>:-O2>)

# lab_add_executable(<target> <sources...>): executable with common flags and the lab's include/ dir.
function(lab_add_executable target)
  add_executable(${target} ${ARGN})
  target_link_libraries(${target} PRIVATE lab_common)
  target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
endfunction()
