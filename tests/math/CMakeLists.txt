engine_add_tests(math
    SOURCES
        scalar_tests.cpp
        vec_tests.cpp
        int_vec_tests.cpp
        simd_tests.cpp
    DEPS
        aurora::math)
