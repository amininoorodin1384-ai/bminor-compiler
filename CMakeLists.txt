cmake_minimum_required(VERSION 3.16)
project(bminor_frontend LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(bminor_core
        src/diagnostic.cpp
        src/lexer.cpp
        src/parser.cpp
        src/highlighter.cpp
        src/completion.cpp
        src/hover.cpp
        src/semantic.cpp
        src/symbol.cpp
        src/type.cpp
)
target_include_directories(bminor_core PUBLIC include)

add_executable(bminor
        src/main.cpp
)
target_link_libraries(bminor PRIVATE bminor_core)

add_executable(bminor_tests
        tests/lexer_tests.cpp
)
target_link_libraries(bminor_tests PRIVATE bminor_core)

add_executable(bminor_parser_tests
        tests/parser_tests.cpp
)
target_link_libraries(bminor_parser_tests PRIVATE bminor_core)

add_executable(bminor_highlighter_tests
        tests/highlighter_tests.cpp
)
target_link_libraries(bminor_highlighter_tests PRIVATE bminor_core)

add_executable(bminor_diagnostic_tests
        tests/diagnostic_tests.cpp
)
target_link_libraries(bminor_diagnostic_tests PRIVATE bminor_core)

add_executable(bminor_type_tests
        tests/type_tests.cpp
)
target_link_libraries(bminor_type_tests PRIVATE bminor_core)

add_executable(bminor_scope_tests
        tests/scope_tests.cpp
)
target_link_libraries(bminor_scope_tests PRIVATE bminor_core)

add_executable(bminor_semantic_tests
        tests/semantic_tests.cpp
)
target_link_libraries(bminor_semantic_tests PRIVATE bminor_core)

add_executable(bminor_typecheck_tests
        tests/typecheck_tests.cpp
)
target_link_libraries(bminor_typecheck_tests PRIVATE bminor_core)

add_executable(bminor_initialization_tests
        tests/initialization_tests.cpp
)
target_link_libraries(bminor_initialization_tests PRIVATE bminor_core)

add_executable(bminor_completion_tests
        tests/completion_tests.cpp
)
target_link_libraries(bminor_completion_tests PRIVATE bminor_core)

add_executable(bminor_hover_tests
        tests/hover_tests.cpp
)
target_link_libraries(bminor_hover_tests PRIVATE bminor_core)

if(MSVC)
    target_compile_options(bminor_core PRIVATE /W4)
    target_compile_options(bminor PRIVATE /W4)
    target_compile_options(bminor_tests PRIVATE /W4)
    target_compile_options(bminor_parser_tests PRIVATE /W4)
    target_compile_options(bminor_highlighter_tests PRIVATE /W4)
    target_compile_options(bminor_diagnostic_tests PRIVATE /W4)
    target_compile_options(bminor_type_tests PRIVATE /W4)
    target_compile_options(bminor_scope_tests PRIVATE /W4)
    target_compile_options(bminor_semantic_tests PRIVATE /W4)
    target_compile_options(bminor_typecheck_tests PRIVATE /W4)
    target_compile_options(bminor_initialization_tests PRIVATE /W4)
    target_compile_options(bminor_completion_tests PRIVATE /W4)
    target_compile_options(bminor_hover_tests PRIVATE /W4)
else()
    target_compile_options(bminor_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_parser_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_highlighter_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_diagnostic_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_type_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_scope_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_semantic_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_typecheck_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_initialization_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_completion_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bminor_hover_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

enable_testing()
add_test(NAME lexer_tests COMMAND bminor_tests)
add_test(NAME parser_tests COMMAND bminor_parser_tests)
add_test(NAME html_highlighter_tests COMMAND bminor_highlighter_tests)
add_test(NAME diagnostic_tests COMMAND bminor_diagnostic_tests)
add_test(NAME type_tests COMMAND bminor_type_tests)
add_test(NAME scope_tests COMMAND bminor_scope_tests)
add_test(NAME semantic_tests COMMAND bminor_semantic_tests)
add_test(NAME typecheck_tests COMMAND bminor_typecheck_tests)
add_test(NAME initialization_tests COMMAND bminor_initialization_tests)
add_test(NAME completion_tests COMMAND bminor_completion_tests)
add_test(NAME hover_tests COMMAND bminor_hover_tests)
add_test(NAME cli_help COMMAND bminor --help)
add_test(
        NAME cli_parse_smoke
        COMMAND bminor --parse "${CMAKE_CURRENT_SOURCE_DIR}/tests/program-smoke.bm"
)
add_test(
        NAME cli_check_smoke
        COMMAND bminor --check "${CMAKE_CURRENT_SOURCE_DIR}/tests/program-smoke.bm"
)
add_test(
        NAME cli_complete_smoke
        COMMAND bminor --complete "${CMAKE_CURRENT_SOURCE_DIR}/tests/program-smoke.bm" 7 3
)
add_test(
        NAME cli_hover_smoke
        COMMAND bminor --hover "${CMAKE_CURRENT_SOURCE_DIR}/tests/program-smoke.bm" 3 12
)
add_test(
        NAME cli_hover_empty_position
        COMMAND bminor --hover "${CMAKE_CURRENT_SOURCE_DIR}/tests/program-smoke.bm" 5 1
)
set_tests_properties(cli_hover_empty_position PROPERTIES WILL_FAIL TRUE)

find_program(BASH_PROGRAM bash)
if(BASH_PROGRAM)
    add_test(
            NAME cli_semantic_smoke
            COMMAND ${BASH_PROGRAM} "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_semantic_smoke.sh"
            $<TARGET_FILE:bminor> "${CMAKE_CURRENT_SOURCE_DIR}/tests/program-smoke.bm"
    )
endif()