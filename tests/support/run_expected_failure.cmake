if (NOT DEFINED PROGRAM OR NOT DEFINED SCENARIO OR NOT DEFINED NAME OR NOT DEFINED EXPECT OR NOT DEFINED WORK_ROOT)
    message(FATAL_ERROR "PROGRAM, SCENARIO, NAME, EXPECT, and WORK_ROOT are required")
endif ()

string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef run_id)
set(work "${WORK_ROOT}/expected-${NAME}-${run_id}")
file(MAKE_DIRECTORY "${work}")
if (DEFINED FIXTURES)
    file(COPY "${FIXTURES}" DESTINATION "${work}")
endif ()

execute_process(COMMAND "${PROGRAM}" "${SCENARIO}" WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 10)
set(transcript "${output}${error}")
if (NOT result STREQUAL "1" OR NOT transcript MATCHES "${EXPECT}")
    message(FATAL_ERROR "${NAME}: expected diagnostic '${EXPECT}' and exit code 1, got ${result}\n${output}\n${error}\nArtifacts: ${work}")
endif ()
file(REMOVE_RECURSE "${work}")
message(STATUS "${NAME}: expected failure reported")
