# The examples; nothing is downloaded. An SDL that find_package does not find is given with
# -DSDL3_DIR=... or the like.
find_package(SDL2 QUIET CONFIG)
find_package(SDL3 QUIET CONFIG)

function(add_example name library)
    add_executable(rt_${name} ${name}/main.c common/host.c common/pty.c)
    target_compile_options(rt_${name} PRIVATE -Wall -Wextra -Wshadow -Wmissing-prototypes)
    target_link_libraries(rt_${name} PRIVATE retroterm ${library} util)
    foreach(model tdv2200 vt100)
        add_test(NAME example_${name}_${model} COMMAND ${CMAKE_COMMAND}
            -DNAME=${name} -DEXAMPLE=$<TARGET_FILE:rt_${name}> -DRT_DUMP=$<TARGET_FILE:rt_dump>
            -DMODEL=${model} -DFOLDER=${CMAKE_CURRENT_BINARY_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check-example.cmake)
    endforeach()
endfunction()

if(SDL3_FOUND)
    add_example(sdl3 SDL3::SDL3)
else()
    message(STATUS "The SDL 3 example is not built: SDL 3 is not found")
endif()
if(SDL2_FOUND)
    add_example(sdl2 SDL2::SDL2)
else()
    message(STATUS "The SDL 2 example is not built: SDL 2 is not found")
endif()
