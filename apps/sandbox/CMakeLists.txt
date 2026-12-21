engine_add_executable(sandbox
    SOURCES 
        src/main.cpp
    DEPS
        aurora::core
        aurora::platform
        aurora::app
)

# The startup settings next to the executable, refreshed on every build.
add_custom_command(TARGET sandbox POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/sandbox.cfg $<TARGET_FILE_DIR:sandbox>/sandbox.cfg
    COMMENT "Copying sandbox.cfg")

if(ENGINE_BUILD_TESTS)
    # Shutdown memory report: a clean exit reports no leaks; --leak injects one.
    add_test(NAME sandbox.shutdown.clean COMMAND sandbox)
    set_tests_properties(sandbox.shutdown.clean PROPERTIES
        PASS_REGULAR_EXPRESSION "memory: no leaks"
        FAIL_REGULAR_EXPRESSION "LEAKS at shutdown")

    add_test(NAME sandbox.shutdown.leak COMMAND sandbox --leak)
    set_tests_properties(sandbox.shutdown.leak PROPERTIES
        PASS_REGULAR_EXPRESSION "memory: tag Debug has 1 live blocks")

    # Cvars from the command line: a known one changes the result, an unknown one is reported.
    add_test(NAME sandbox.cvar.command_line COMMAND sandbox +sandbox.square_count 10)
    set_tests_properties(sandbox.cvar.command_line PROPERTIES
        PASS_REGULAR_EXPRESSION "the first 10 squares add up to 285")

    add_test(NAME sandbox.cvar.unknown COMMAND sandbox +sandbox.missing 1)
    set_tests_properties(sandbox.cvar.unknown PROPERTIES
        PASS_REGULAR_EXPRESSION "unknown cvar \"sandbox.missing\"")

    # sandbox.cfg is read before the game registers its actions, so its bindings come first.
    add_test(NAME sandbox.config COMMAND sandbox)
    set_tests_properties(sandbox.config PROPERTIES
        PASS_REGULAR_EXPRESSION "action jump: j, mouse_right, space, mouse_left")

    # The engine loop: 30 fixed steps at four times real speed are exactly half a second of game time.
    add_test(NAME sandbox.loop COMMAND sandbox +sandbox.steps 30 +time.scale 4)
    set_tests_properties(sandbox.loop PROPERTIES
        PASS_REGULAR_EXPRESSION "ran 30 steps: 0.500 s of game time")

    # Crash handling: a crash and a fatal error each leave a minidump and the log file next to the
    # executable, under names of their own. A script runs the sandbox itself, because CTest reports a
    # process that ends with an exception as a crash even under WILL_FAIL, then checks the files.
    foreach(case crash fatal)
        add_test(NAME sandbox.${case}
            COMMAND ${CMAKE_COMMAND} -DSANDBOX=$<TARGET_FILE:sandbox> -DCASE=${case}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/check_crash_files.cmake)
    endforeach()

    # The other runs share sandbox.log.
    get_property(sandbox_tests DIRECTORY PROPERTY TESTS)
    set_tests_properties(${sandbox_tests} PROPERTIES RESOURCE_LOCK sandbox_files)
endif()
