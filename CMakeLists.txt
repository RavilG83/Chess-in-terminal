cmake_minimum_required(VERSION 3.20)

project(chess_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(chess
    src/chess.cpp
    src/movegen.cpp
)

target_include_directories(chess PUBLIC src)

add_executable(chess_engine
    src/main.cpp
)

target_link_libraries(chess_engine PRIVATE chess)

include(CTest)

if(BUILD_TESTING)
    add_executable(tests
        tests/tests.cpp
    )

    target_link_libraries(tests PRIVATE chess)

    add_test(NAME chess_tests COMMAND tests)
endif()
