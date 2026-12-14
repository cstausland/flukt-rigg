# Compiler options for Rigg's own targets: the same warnings as Flukt's.

function(rigg_target_options target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus /bigobj)
        if(RIGG_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Woverloaded-virtual
            -Wcast-align -Wformat=2 -Wimplicit-fallthrough)
        # No fused multiply-adds, so that Rigg writes the same numbers on ARM as on x86-64 and in
        # WebAssembly: GCC on ARM fuses a*b + c by default, and an imported plate's position
        # came out as -5e-18 m where it is 0.
        target_compile_options(${target} PRIVATE -ffp-contract=off)
        if(RIGG_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
