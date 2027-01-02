# Stamps the build number (commit count) and short hash into the staged default.cfg.
# Run with: cmake -DSRC=<repo> -DCFG=<staged default.cfg> -P version.cmake
set(version "unknown build")
find_program(GIT git)
if(GIT AND EXISTS ${SRC}/.git)
    execute_process(COMMAND ${GIT} -C ${SRC} rev-list --count HEAD
        OUTPUT_VARIABLE count OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE r1)
    execute_process(COMMAND ${GIT} -C ${SRC} rev-parse --short=7 HEAD
        OUTPUT_VARIABLE hash OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE r2)
    if(r1 EQUAL 0 AND r2 EQUAL 0)
        set(version "build ${count} (${hash})")
    endif()
endif()
file(APPEND ${CFG} "\nset hl_version \"${version}\"\n")
