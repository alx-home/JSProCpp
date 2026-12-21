cmake_minimum_required(VERSION 3.14)

project(JSProCpp_tests)

# Enable testing
include(CTest)
enable_testing()

# Add Catch2 (header-only, via FetchContent)
include(FetchContent)
FetchContent_Declare(
   Catch2
   GIT_REPOSITORY https://github.com/catchorg/Catch2.git
   GIT_TAG v3.5.2
)
FetchContent_MakeAvailable(Catch2)

option(JSPROCPP_FETCH_CPPCORO "Fetch cppcoro for benchmark comparison tests" ON)
option(
   JSPROCPP_CPPCORO_USE_CLANG_SHIM
   "Use local shim for <experimental/coroutine> with compilers that only provide <coroutine>"
   ON
)
set(
   JSPROCPP_CPPCORO_GIT_REPOSITORY
   "https://github.com/lewissbaker/cppcoro.git"
   CACHE STRING
   "Git repository used to fetch cppcoro"
)
set(
   JSPROCPP_CPPCORO_GIT_TAG
   "master"
   CACHE STRING
   "Git tag or branch used to fetch cppcoro"
)

# Test executable
file(GLOB_RECURSE JSPROCPP_TEST_SOURCES CONFIGURE_DEPENDS
   "${CMAKE_CURRENT_SOURCE_DIR}/Promise/*.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/Resolver/*.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/Synchronization/*.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/MessageQueue/*.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/Pool/*.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/Memory/*.cpp"
)

add_executable(JSProCpp_test ${JSPROCPP_TEST_SOURCES} "${CMAKE_CURRENT_SOURCE_DIR}/Main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/ExplicitInstantiation.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/ExplicitInstantiationOptOut.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/WindowsMacroSafety.cpp")

# Sanitizer builds run 10-20x slower: scale every per-test deadline instead of relaxing the sources.
set(JSPROCPP_TEST_TIMEOUT_SCALE 1 CACHE STRING "Multiplier applied to the test deadlines")
target_compile_definitions(JSProCpp_test PRIVATE
   JSPROCPP_TEST_TIMEOUT_SCALE=${JSPROCPP_TEST_TIMEOUT_SCALE}
)

target_include_directories(JSProCpp_test PRIVATE
   ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(JSProCpp_test PRIVATE
   alx-home::jsprocpp
   Catch2::Catch2
)

set(JSPROCPP_HAS_CPPCORO_BENCHMARK_VALUE 0)

if(JSPROCPP_FETCH_CPPCORO)
   FetchContent_Declare(
      cppcoro
      GIT_REPOSITORY ${JSPROCPP_CPPCORO_GIT_REPOSITORY}
      GIT_TAG ${JSPROCPP_CPPCORO_GIT_TAG}
   )

   FetchContent_GetProperties(cppcoro)

   if(NOT cppcoro_POPULATED)
      FetchContent_Populate(cppcoro)
   endif()

   if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" AND JSPROCPP_CPPCORO_USE_CLANG_SHIM)
      target_include_directories(JSProCpp_test PRIVATE
         ${CMAKE_CURRENT_SOURCE_DIR}/shims
      )
   endif()

   if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
      # cppcoro predates GCC's standard coroutine support and only detects Clang.
      target_compile_definitions(JSProCpp_test PRIVATE
         CPPCORO_COMPILER_SUPPORTS_SYMMETRIC_TRANSFER=1
      )

      # cppcoro uses std::exchange without including <utility>.
      set_source_files_properties(${cppcoro_SOURCE_DIR}/lib/static_thread_pool.cpp PROPERTIES
         COMPILE_OPTIONS "-include;utility"
      )
   endif()

   target_include_directories(JSProCpp_test PRIVATE
      ${cppcoro_SOURCE_DIR}/include
      ${cppcoro_SOURCE_DIR}/lib
   )

   set(JSPROCPP_HAS_CPPCORO_BENCHMARK_VALUE 1)

   set(JSPROCPP_CPPCORO_SOURCE
      ${cppcoro_SOURCE_DIR}/lib/static_thread_pool.cpp
      ${cppcoro_SOURCE_DIR}/lib/auto_reset_event.cpp
      ${cppcoro_SOURCE_DIR}/lib/lightweight_manual_reset_event.cpp
      ${cppcoro_SOURCE_DIR}/lib/spin_mutex.cpp
      ${cppcoro_SOURCE_DIR}/lib/spin_wait.cpp
   )
   target_sources(JSProCpp_test PRIVATE
      ${JSPROCPP_CPPCORO_SOURCE}
   )

   if(MSVC)
      # Use standard-compatible coroutine mode to avoid disabling <coroutine>.
      target_compile_options(JSProCpp_test PRIVATE /await:strict)
   endif()

   if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      set_source_files_properties(${JSPROCPP_CPPCORO_SOURCE} PROPERTIES
         COMPILE_OPTIONS "-clang:-Wno-gnu-anonymous-struct;-clang:-Wno-nested-anon-types"
      )
   endif()

   if(WIN32)
      target_sources(JSProCpp_test PRIVATE
         ${cppcoro_SOURCE_DIR}/lib/win32.cpp
      )
      # win32.cpp is not part of JSPROCPP_CPPCORO_SOURCE, so it needs its own warning opt-out.
      if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
         set_source_files_properties(${cppcoro_SOURCE_DIR}/lib/win32.cpp PROPERTIES
            COMPILE_OPTIONS "-clang:-Wno-gnu-anonymous-struct;-clang:-Wno-nested-anon-types"
         )
      endif()
      target_link_libraries(JSProCpp_test PRIVATE synchronization)
   endif()
endif()

target_compile_definitions(JSProCpp_test PRIVATE
   JSPROCPP_HAS_CPPCORO_BENCHMARK=${JSPROCPP_HAS_CPPCORO_BENCHMARK_VALUE}
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
   target_compile_options(JSProCpp_test PRIVATE -Wno-c2y-extensions)
endif()

add_test(NAME JSProCpp_test COMMAND JSProCpp_test)

# Normally inherited from alx-home::jsprocpp (PUBLIC); repeated here so the test executable keeps
# a consistent view even when the library target is replaced by a prebuilt one.
if(JSPROCPP_MEMCHECK)
   target_compile_definitions(JSProCpp_test PUBLIC JSPROCPP_MEMCHECK)

   if(JSPROCPP_MEMCHECK_FULL)
      target_compile_definitions(JSProCpp_test PUBLIC JSPROCPP_MEMCHECK_FULL)
   endif(JSPROCPP_MEMCHECK_FULL)
endif(JSPROCPP_MEMCHECK)
