cmake_minimum_required(VERSION 3.16)
project(o2i_ir LANGUAGES CXX)

# The IR conformance vectors (tests/conformance/ir-v1 of orthography2ipa).
set(O2I_CONFORMANCE_DIR "" CACHE PATH "Directory of the IR v1 conformance .jsonl files")

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(o2i_ir STATIC
  src/json.cpp
  src/pattern.cpp
  src/layout.cpp
  src/core.cpp
  src/beam.cpp
  src/syllables.cpp
  src/text.cpp)
target_include_directories(o2i_ir
  PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(o2i_ir PUBLIC cxx_std_17)
set_target_properties(o2i_ir PROPERTIES CXX_EXTENSIONS OFF)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(o2i_ir PRIVATE -Wall -Wextra)
endif()

add_executable(o2i-ir tools/cli.cpp)
target_link_libraries(o2i-ir PRIVATE o2i_ir)

add_executable(o2i-ir-conformance tools/conformance.cpp)
target_link_libraries(o2i-ir-conformance PRIVATE o2i_ir)
target_include_directories(o2i-ir-conformance PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

include(CTest)
if(BUILD_TESTING)
  if(O2I_CONFORMANCE_DIR)
    file(GLOB O2I_VECTORS "${O2I_CONFORMANCE_DIR}/*.jsonl")
    add_test(NAME o2i_ir_conformance COMMAND o2i-ir-conformance ${O2I_VECTORS})
  else()
    message(STATUS "o2i_ir: O2I_CONFORMANCE_DIR is not set; the conformance test is skipped")
  endif()
endif()
