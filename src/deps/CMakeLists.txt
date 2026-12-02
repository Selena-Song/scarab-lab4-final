find_package(Git)
if(GIT_FOUND)
    # The default simulator needs XED and mbuild. DynamoRIO is required only
    # when building the trace frontend; avoid cloning it for core-only builds.
    set(scarab_submodules src/deps/mbuild src/deps/xed)
    if(DEFINED ENV{SCARAB_ENABLE_PT_MEMTRACE})
        list(APPEND scarab_submodules src/deps/dynamorio)
    endif()
    execute_process(COMMAND ${GIT_EXECUTABLE} submodule update --init --recursive -- ${scarab_submodules}
                    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/..
                    RESULT_VARIABLE GIT_SUBMOD_RESULT)
    if(NOT GIT_SUBMOD_RESULT EQUAL "0")
        message(FATAL_ERROR "Updating git submodules failed: ${GIT_SUBMOD_RESULT}")
    endif()
else()
  message(FATAL_ERROR "Could not find git binary in the system")
endif()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/xed/mfile.py
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/xed"
        COMMAND_ECHO STDOUT
        RESULT_VARIABLE XED_BUILD_RESULT
    )
    if(NOT XED_BUILD_RESULT EQUAL 0)
        message(FATAL_ERROR "Building XED failed: ${XED_BUILD_RESULT}")
    endif()
else()
  message(FATAL_ERROR "Could not find python3 in the system")
endif()

set($ENV{TARGET} ia32)
add_library(xed INTERFACE)
target_include_directories(xed INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/xed/include/public/xed/)
target_include_directories(xed INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/xed/obj/)
target_link_libraries(xed INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/xed/obj/libxed.a)

if(DEFINED ENV{SCARAB_ENABLE_PT_MEMTRACE})
  add_subdirectory(dynamorio)
  add_library(pt_memtrace INTERFACE)

  target_include_directories(pt_memtrace
    INTERFACE
    ${CMAKE_BINARY_DIR}/deps/dynamorio/include/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/ext/drcovlib/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/ext/drmgr/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/ext/drcontainers/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/core/lib/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/clients/drcachesim/reader/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/clients/drcachesim/common/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/clients/drcachesim/tracer/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/clients/drcachesim/scheduler/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/clients/drcachesim/
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamorio/third_party/zlib/contrib/
    )

  target_link_libraries(pt_memtrace
    INTERFACE
    drmemtrace_raw2trace
    directory_iterator
    drfrontendlib
    drutil_static
    drmgr_static
    drmemfuncs

    drlibc
    drcovlib_static
    drx_static
    drreg_static
    drcontainers
    drmemtrace_analyzer
    minizip
    xed
    snappy
    dl
    config++
    z
    rt
    pthread
    )
endif()
