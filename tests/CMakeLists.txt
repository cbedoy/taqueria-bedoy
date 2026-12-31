# Engine tests: plain C++, no JUCE.
add_executable(EngineTests EngineTests.cpp)
target_include_directories(EngineTests PRIVATE "${PROJECT_SOURCE_DIR}/shared" "${PROJECT_SOURCE_DIR}/plugins")
target_compile_options(EngineTests PRIVATE -Wall -Wextra -Wshadow)
add_test(NAME engines COMMAND EngineTests)
