include(FetchContent)

set(MI_OVERRIDE     OFF CACHE BOOL "" FORCE)
set(MI_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(MI_BUILD_STATIC ON  CACHE BOOL "" FORCE)
set(MI_BUILD_OBJECT OFF CACHE BOOL "" FORCE)
set(MI_BUILD_TESTS  OFF CACHE BOOL "" FORCE)
set(MI_DEBUG        OFF CACHE STRING "" FORCE)

FetchContent_Declare(mimalloc
    GIT_REPOSITORY https://github.com/microsoft/mimalloc.git
    GIT_TAG        v3.6.1
    GIT_SHALLOW    TRUE
    SYSTEM)
FetchContent_MakeAvailable(mimalloc)
set_target_properties(mimalloc-static PROPERTIES FOLDER "third_party")
target_compile_definitions(mimalloc-static PRIVATE $<$<CONFIG:Debug>:MI_DEBUG=2>)

# Tracy profiler client, Debug and Development only (Shipping neither links nor calls it).
# Started only on request (the cvar profiler.enabled): manual lifetime with delayed init means a
# process that does not start it, such as every test, creates no thread, calibrates nothing and
# allocates nothing. Once started: on demand (nothing is collected until a viewer connects),
# localhost only, no broadcast, no crash handler (ours is the only one), and no call stacks
# (they would load every module's symbols with DbgHelp, which is single-threaded and also used by
# the crash handler).
set(TRACY_ENABLE           ON  CACHE BOOL "" FORCE)
set(TRACY_MANUAL_LIFETIME  ON  CACHE BOOL "" FORCE)
set(TRACY_ON_DEMAND        ON  CACHE BOOL "" FORCE)
set(TRACY_ONLY_LOCALHOST   ON  CACHE BOOL "" FORCE)
set(TRACY_NO_BROADCAST     ON  CACHE BOOL "" FORCE)
set(TRACY_NO_CRASH_HANDLER ON  CACHE BOOL "" FORCE)
set(TRACY_NO_CALLSTACK     ON  CACHE BOOL "" FORCE)
set(TRACY_STATIC           ON  CACHE BOOL "" FORCE)

FetchContent_Declare(tracy
    GIT_REPOSITORY https://github.com/wolfpld/tracy.git
    GIT_TAG        v0.15.1
    GIT_SHALLOW    TRUE
    SYSTEM)
FetchContent_MakeAvailable(tracy)
# Built only when a configuration links it.
set_target_properties(TracyClient PROPERTIES FOLDER "third_party" EXCLUDE_FROM_ALL ON)
# Not a CMake option in v0.15.1; manual lifetime needs it, in every file that includes Tracy.
target_compile_definitions(TracyClient PUBLIC TRACY_DELAYED_INIT)

engine_add_layer(core
    SOURCES
        src/log.cpp
        src/profile.cpp
        src/assert.cpp
        src/string_id.cpp
        src/command.cpp
        src/cvar.cpp
        src/memory/allocator.cpp
        src/memory/arena.cpp
        src/memory/heap.cpp
        src/memory/memory_report.cpp
        src/memory/pool.cpp
        src/memory/virtual_buffer.cpp
        src/win32/virtual_memory.cpp
        include/core/types.h
        include/core/log.h
        include/core/assert.h
        include/core/handle.h
        include/core/hash.h
        include/core/string_id.h
        include/core/command.h
        include/core/cvar.h
        include/core/delegate.h
        include/core/containers/event_queue.h
        include/core/containers/array.h
        include/core/containers/dense_array.h
        include/core/containers/handle_pool.h
        include/core/containers/ref_pool.h
        include/core/containers/hash_map.h
        include/core/memory/align.h
        include/core/memory/allocator.h
        include/core/memory/arena.h
        include/core/memory/heap.h
        include/core/memory/memory_report.h
        include/core/memory/memory_tag.h
        include/core/memory/pool.h
        include/core/memory/virtual_buffer.h
        include/core/memory/virtual_memory.h
        include/core/profile.h
)
target_link_libraries(core PRIVATE mimalloc-static)
# Public: the profiling macros expand in every module that includes core/profile.h.
target_link_libraries(core PUBLIC $<$<CONFIG:Debug,RelWithDebInfo>:Tracy::TracyClient>)

# Global new/delete. An OBJECT library, so its object always reaches the link of every
# executable created with engine_add_executable.
add_library(core_new_delete OBJECT src/memory/new_delete.cpp)
add_library(aurora::new_delete ALIAS core_new_delete)
target_link_libraries(core_new_delete PRIVATE aurora::core)
engine_configure_target(core_new_delete)
set_target_properties(core_new_delete PROPERTIES FOLDER "engine")
