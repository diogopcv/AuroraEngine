engine_add_tests(platform
    SOURCES
        time_tests.cpp
        file_tests.cpp
        thread_tests.cpp
    DEPS
        aurora::platform)
