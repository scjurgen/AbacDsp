# Lua compiled as C++ (not C): lua_error then unwinds like a C++ exception instead of a
# longjmp that would skip destructors. Shared by the plugin and the unittests.
if(NOT TARGET birdsynth_lua)
    set(BIRDSYNTH_LUA_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../3rdparty/lua")
    set(BIRDSYNTH_SOL2_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../3rdparty/sol2")
    file(GLOB BIRDSYNTH_LUA_SOURCES "${BIRDSYNTH_LUA_DIR}/*.c")
    list(
        FILTER BIRDSYNTH_LUA_SOURCES
        EXCLUDE
        REGEX ".*/(lua|luac|onelua|ltests)\\.c$"
    )
    set_source_files_properties(
        ${BIRDSYNTH_LUA_SOURCES}
        PROPERTIES LANGUAGE CXX
    )
    add_library(birdsynth_lua STATIC ${BIRDSYNTH_LUA_SOURCES})
    target_include_directories(
        birdsynth_lua
        SYSTEM
        PUBLIC "${BIRDSYNTH_LUA_DIR}" "${BIRDSYNTH_SOL2_DIR}/include"
    )
    target_compile_definitions(birdsynth_lua PUBLIC SOL_USING_CXX_LUA=1)
    if(APPLE)
        target_compile_definitions(birdsynth_lua PUBLIC LUA_USE_MACOSX)
    elseif(UNIX)
        target_compile_definitions(birdsynth_lua PUBLIC LUA_USE_LINUX)
    elseif(WIN32)
        target_compile_definitions(birdsynth_lua PUBLIC LUA_USE_WINDOWS)
    endif()
    set_target_properties(birdsynth_lua PROPERTIES FOLDER "Examples/birdsynth")
endif()
