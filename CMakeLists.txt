cmake_minimum_required(VERSION 3.24)
project(BoGoTiengViet VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static CRT for every binary: no VC++ redistributable needed, no cross-module heap sharing.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(BGTV_BUILD_APP "Build bogotiengviet.exe (x64 only)" ON)
option(BGTV_BUILD_TESTS "Build test runners" ON)

if(MSVC)
  add_compile_options(/utf-8 /W4 /permissive- /Zc:__cplusplus /EHsc /wd4100 /wd4189 /wd4458)
  add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(BGTV_ARCH x64)
else()
  set(BGTV_ARCH x86)
endif()

# ---- Core (pure C++20) ----
add_library(bgtv_core STATIC
  src/core/vn_text.cpp
  src/core/composer.cpp
  src/core/engine.cpp
  src/core/lexicon.cpp
  src/core/converter.cpp
  src/core/profiles.cpp
  src/core/snapshot.cpp
  src/core/teacher_style.cpp)
target_include_directories(bgtv_core PUBLIC src/core/include src/common)

if(BGTV_BUILD_TESTS)
  add_executable(bgtv_golden tests/core/golden_runner.cpp)
  target_link_libraries(bgtv_golden PRIVATE bgtv_core)
  # Benchmark vs VietTelex's public suite (CSV not shipped: pass its path). Not part of ctest.
  add_executable(bgtv_suite_bench tests/core/suite_bench.cpp)
  target_link_libraries(bgtv_suite_bench PRIVATE bgtv_core)
  add_executable(bgtv_core_props tests/core/property_tests.cpp)
  target_link_libraries(bgtv_core_props PRIVATE bgtv_core)
  enable_testing()
  add_test(NAME golden COMMAND bgtv_golden
    ${CMAKE_SOURCE_DIR}/tests/golden_cases.json ${CMAKE_SOURCE_DIR}/tests/advanced_cases.json)
  add_test(NAME core_properties COMMAND bgtv_core_props ${CMAKE_SOURCE_DIR}/tests/fixtures/corpus_telex_vni.json)
endif()

# ---- SQLite (pinned amalgamation, see third_party/sqlite/VERSION.txt) ----
if(EXISTS ${CMAKE_SOURCE_DIR}/third_party/sqlite/sqlite3.c)
  add_library(sqlite3 STATIC third_party/sqlite/sqlite3.c)
  target_include_directories(sqlite3 PUBLIC third_party/sqlite)
  target_compile_definitions(sqlite3 PRIVATE SQLITE_DQS=0 SQLITE_DEFAULT_FOREIGN_KEYS=1 SQLITE_OMIT_LOAD_EXTENSION
                             SQLITE_THREADSAFE=1 SQLITE_DEFAULT_WAL_SYNCHRONOUS=2)
  if(MSVC)
    target_compile_options(sqlite3 PRIVATE /W0)
  endif()
  set(BGTV_HAVE_SQLITE ON)
endif()

# ---- Windows pieces ----
if(WIN32 AND EXISTS ${CMAKE_SOURCE_DIR}/src/platform/windows/CMakeLists.txt)
  add_subdirectory(src/platform/windows)
endif()

if(BGTV_BUILD_TESTS)
  add_executable(bgtv_sha3sum tools/sha3sum.cpp)
endif()

