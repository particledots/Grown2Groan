# The Groan audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse Filter.h, Lfo.h and Limiter.h on their own (header only).

add_library(groan_engine STATIC
    src/Engine.cpp
    src/Equations.cpp
    src/Decimator.cpp
)

target_include_directories(groan_engine PUBLIC include)
target_compile_features(groan_engine PUBLIC cxx_std_17)

if(GROAN_BUILD_TESTS)
    add_executable(groan_engine_test tests/engine_test.cpp)
    target_link_libraries(groan_engine_test PRIVATE groan_engine)
    add_test(NAME engine COMMAND groan_engine_test)
endif()
