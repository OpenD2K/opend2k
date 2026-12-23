# Applies PATCH_FILE to the current directory (the SDL source tree) with `git apply`; does nothing when it is
# already applied (reverse check passes); line endings do not matter (Windows). Run as the PATCH_COMMAND of FetchContent_Declare(SDL3).
find_package(Git QUIET)
if(NOT GIT_FOUND)
    message(FATAL_ERROR "ApplySdlPatch: git is needed to patch SDL (${PATCH_FILE})")
endif()
execute_process(COMMAND "${GIT_EXECUTABLE}" apply --reverse --check --ignore-whitespace "${PATCH_FILE}"
    RESULT_VARIABLE already OUTPUT_QUIET ERROR_QUIET)
if(already EQUAL 0)
    message(STATUS "SDL patch already applied: ${PATCH_FILE}")
    return()
endif()
execute_process(COMMAND "${GIT_EXECUTABLE}" apply --ignore-whitespace "${PATCH_FILE}" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "ApplySdlPatch: could not apply ${PATCH_FILE}")
endif()
message(STATUS "SDL patch applied: ${PATCH_FILE}")
