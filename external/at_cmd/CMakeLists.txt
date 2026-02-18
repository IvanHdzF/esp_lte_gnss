cmake_minimum_required(VERSION 3.16)

project(at
  VERSION 0.1.0
  LANGUAGES C
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Options
option(AT_BUILD_TESTS "Build AT tests" OFF)


# ---------------------------------------------------------------------------
# AT Core (portable parser)
# ---------------------------------------------------------------------------
add_library(at_core STATIC
  src/at_core.c
)
add_library(at::core ALIAS at_core)

target_include_directories(at_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
        $<INSTALL_INTERFACE:include>

    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/src
)

target_compile_options(at_core PRIVATE
  -Wall -Wextra -Wpedantic
)

# ---------------------------------------------------------------------------
# AT Driver (command manager)
# ---------------------------------------------------------------------------
add_library(at_driver STATIC
  src/at_driver.c
)
add_library(at::driver ALIAS at_driver)

target_link_libraries(at_driver
  PUBLIC at_core
)

target_include_directories(at_driver
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
        $<INSTALL_INTERFACE:include>

    PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/src
)

target_compile_options(at_driver PRIVATE
  -Wall -Wextra -Wpedantic
)

# ---------------------------------------------------------------------------
# Public wrapper target
# Consumers link against at::at
# ---------------------------------------------------------------------------
add_library(at INTERFACE)
add_library(at::at ALIAS at)

target_link_libraries(at INTERFACE
  at_core
  at_driver
)

target_include_directories(at INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
  $<INSTALL_INTERFACE:include>
)

# ---------------------------------------------------------------------------
# Tests (Unity)
# ---------------------------------------------------------------------------
if (AT_BUILD_TESTS)
  enable_testing()

  add_library(unity STATIC
    ${CMAKE_CURRENT_LIST_DIR}/externals/unity/src/unity.c
  )

  target_include_directories(unity PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/externals/unity/src
  )

  target_compile_options(unity PRIVATE -Wall -Wextra -Wpedantic)

  # -------------------------------
  # Unity Test Helper
  # -------------------------------
  function(add_unity_test TEST_NAME TEST_SOURCE)
    add_executable(${TEST_NAME}
      ${TEST_SOURCE}
    )

    target_link_libraries(${TEST_NAME} PRIVATE
      ${ARGN}
      unity
    )

    target_include_directories(${TEST_NAME} PRIVATE
      ${CMAKE_CURRENT_LIST_DIR}/include
      ${CMAKE_CURRENT_LIST_DIR}/src
      ${CMAKE_CURRENT_LIST_DIR}/tests
    )

    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
  endfunction()

  # -------------------------------
  # Tests
  # -------------------------------
  add_unity_test(test_at_core
    tests/test_at_core.c
    at_core
  )

  add_unity_test(test_at_driver
    tests/test_at_driver.c
    at_core
    at_driver
  )

endif()