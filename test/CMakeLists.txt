find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Use the clang-tidy of the LLVM the plugin is built against
find_program(CLANG_TIDY
    NAMES clang-tidy-${LLVM_VERSION_MAJOR} clang-tidy
    HINTS ${LLVM_TOOLS_BINARY_DIR}
    NO_DEFAULT_PATH)
if(NOT CLANG_TIDY)
    find_program(CLANG_TIDY NAMES clang-tidy-${LLVM_VERSION_MAJOR} clang-tidy REQUIRED)
endif()

file(GLOB TEST_FILES ${CMAKE_CURRENT_LIST_DIR}/*.c)
foreach(test_file ${TEST_FILES})
    get_filename_component(test_name ${test_file} NAME_WE)
    add_test(NAME ${test_name}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/run_test.py
            ${CLANG_TIDY} $<TARGET_FILE:PostgresCheck> ${test_file})
endforeach()
