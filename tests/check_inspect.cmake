execute_process(COMMAND "${inspector}" "${report}" 320 RESULT_VARIABLE status OUTPUT_VARIABLE result)
if(NOT status EQUAL 0 OR result MATCHES "Cedar Point|Scattered clouds")
    message(FATAL_ERROR "Inspector failed or printed form values")
endif()
foreach(expected IN ITEMS
    "document \"Night Almanac / Field Report\" x=0 y=0 width=320"
    "heading \"Field report\""
    "field \"Viewing spot\""
    "select \"Cloud cover\""
    "checkbox \"Moon visible\""
    "button \"Preview report\""
    "actions=focus,press,choose")
    string(FIND "${result}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Inspector omitted ${expected}")
    endif()
endforeach()
foreach(invalid IN ITEMS 0 8193 320px)
    execute_process(COMMAND "${inspector}" "${report}" "${invalid}" RESULT_VARIABLE status ERROR_QUIET)
    if(NOT status EQUAL 2)
        message(FATAL_ERROR "Inspector accepted invalid width ${invalid}")
    endif()
endforeach()
