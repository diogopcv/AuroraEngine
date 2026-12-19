# Runs `sandbox --crash` or `sandbox --fatal` and checks what it left next to the executable.
#   cmake -DSANDBOX=<path to sandbox> -DCASE=crash|fatal -P check_crash_files.cmake

get_filename_component(dir "${SANDBOX}" DIRECTORY)
set(dump "${dir}/test_${CASE}.dmp")
set(log  "${dir}/test_${CASE}.log")
file(REMOVE "${dump}" "${log}")

execute_process(
    COMMAND "${SANDBOX}" --${CASE} --log test_${CASE}.log --dump test_${CASE}.dmp
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE  output)
message(STATUS "sandbox --${CASE} ended with: ${result}")
if(result STREQUAL "0")
    message(FATAL_ERROR "sandbox --${CASE} exited normally:\n${output}")
endif()

set(log_text "(no log file)")
if(EXISTS "${log}")
    file(READ "${log}" log_text)
endif()

if(NOT EXISTS "${dump}")
    message(FATAL_ERROR "no minidump at ${dump}\nlog:\n${log_text}\noutput:\n${output}")
endif()
# Compared as hex: a text read of a binary file is not reliable on Windows.
file(READ "${dump}" magic LIMIT 4 HEX)
if(NOT magic STREQUAL "4d444d50") # "MDMP"
    message(FATAL_ERROR "${dump} is not a minidump (starts with bytes ${magic})")
endif()

if(CASE STREQUAL "crash")
    set(expected "writing through a null pointer")
else()
    set(expected "unrecoverable error example \\(code 42\\)")
endif()
foreach(pattern "${expected}" "crash: [^\n]*minidump written to test_${CASE}.dmp")
    if(NOT log_text MATCHES "${pattern}")
        message(FATAL_ERROR "${log} does not contain '${pattern}'\nlog:\n${log_text}\noutput:\n${output}")
    endif()
endforeach()
message(STATUS "minidump and log file found for ${CASE}")
