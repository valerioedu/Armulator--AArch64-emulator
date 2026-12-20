cmake_minimum_required(VERSION 3.20)
project(armulator)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_executable(armulator ${SOURCES})

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(armulator PRIVATE
        -fcontracts
        -fcontract-evaluation-semantic=enforce
        -Wall
        -Wextra
        -Wpedantic
        -O3
        -flto=auto
        -march=native
    )
    target_link_options(armulator PRIVATE
        -fcontracts
        -flto=auto
        -march=native
    )
else()
    target_compile_options(armulator PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -O3
        -flto=auto
        -march=native
    )
endif()

target_include_directories(armulator PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

find_program(AARCH64_AS NAMES aarch64-linux-gnu-as aarch64-elf-as)
find_program(AARCH64_OBJCOPY NAMES aarch64-linux-gnu-objcopy aarch64-elf-objcopy)

if(AARCH64_AS AND AARCH64_OBJCOPY)
    set(TEST_ASM ${CMAKE_CURRENT_SOURCE_DIR}/tests/test.s)
    set(TEST_OBJ ${CMAKE_CURRENT_BINARY_DIR}/test.o)
    set(TEST_BIN ${CMAKE_CURRENT_BINARY_DIR}/test.bin)

    add_custom_command(
        OUTPUT ${TEST_BIN}
        COMMAND ${AARCH64_AS} ${TEST_ASM} -o ${TEST_OBJ}
        COMMAND ${AARCH64_OBJCOPY} -O binary ${TEST_OBJ} ${TEST_BIN}
        DEPENDS ${TEST_ASM}
        COMMENT "Assembling test.s into raw AArch64 binary"
    )

    add_custom_target(test_binary ALL DEPENDS ${TEST_BIN})
else()
    message(WARNING "AArch64 binutils not found; skipping test.bin assembly")
endif()

option(LOGGING "Enable register logging" OFF)
option(BENCHMARK "Enable benchmarking" OFF)

if(LOGGING)
    target_compile_definitions(armulator PRIVATE LOGGING)
endif()

if(BENCHMARK)
    target_compile_definitions(armulator PRIVATE BENCHMARK)
endif()