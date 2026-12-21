engine_add_layer(platform
    SOURCES
        src/input.cpp
        src/win32/time.cpp
        src/win32/log_file.cpp
        src/win32/log_file_internal.h
        src/win32/crash.cpp
        src/win32/window.cpp
        src/win32/file.cpp
        src/win32/thread.cpp
        src/win32/utf16.cpp
        src/win32/utf16.h
        src/win32/win32.h
        include/platform/time.h
        include/platform/file.h
        include/platform/thread.h
        include/platform/log_file.h
        include/platform/crash.h
        include/platform/window.h
        include/platform/input.h
    DEPS
        aurora::core
)

# MiniDumpWriteDump
target_link_libraries(platform PRIVATE dbghelp)
