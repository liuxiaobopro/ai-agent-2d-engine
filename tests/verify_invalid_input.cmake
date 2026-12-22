execute_process(
    COMMAND "${AGENT2D_EXE}" validate --project "${PROJECT_DIR}/samples/minimal/missing-project.json"
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error_output
)

if(exit_code EQUAL 0)
    message(FATAL_ERROR "Invalid project input unexpectedly returned success.")
endif()

string(JSON response_ok ERROR_VARIABLE json_error GET "${output}" ok)
if(json_error)
    message(FATAL_ERROR "CLI output was not valid JSON: ${json_error}; stderr: ${error_output}; stdout: ${output}")
endif()
if(response_ok STREQUAL "true")
    message(FATAL_ERROR "CLI reported ok=true for invalid project input.")
endif()

string(JSON diagnostic_code ERROR_VARIABLE diagnostic_error GET "${output}" diagnostics 0 code)
if(diagnostic_error OR NOT diagnostic_code STREQUAL "file_not_found")
    message(FATAL_ERROR "Expected a file_not_found diagnostic, got '${diagnostic_code}': ${output}")
endif()
