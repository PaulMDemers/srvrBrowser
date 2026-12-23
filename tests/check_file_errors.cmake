# Run the real CLI without a display. Reject a missing file, directory or
# oversize document before SDL initialization, with a path and diagnostic.
function(reject_file path reason)
    execute_process(COMMAND "${viewer}" "${path}"
        RESULT_VARIABLE rc ERROR_VARIABLE message TIMEOUT 5)
    string(FIND "${message}" "${path}:" offset)
    if(NOT rc STREQUAL "1" OR NOT offset EQUAL 0 OR NOT message MATCHES "${reason}")
        message(FATAL_ERROR "Unexpected file error (${rc}): ${message}")
    endif()
endfunction()
reject_file("${CMAKE_CURRENT_BINARY_DIR}/absent.html" ".+")
reject_file("${CMAKE_CURRENT_BINARY_DIR}" ".+")
string(REPEAT "x" 1048577 text)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/oversize.html" "${text}")
reject_file("${CMAKE_CURRENT_BINARY_DIR}/oversize.html" "input byte limit exceeded")
