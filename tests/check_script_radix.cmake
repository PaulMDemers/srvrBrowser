if(NOT DEFINED runner OR NOT DEFINED root)
    message(FATAL_ERROR "Pass -Drunner and -Droot")
endif()

# These complete Test262 scripts must fail while parsing the final literal.
# An earlier syntax error or a runtime failure in $DONOTEVALUATE is a failure.
function(check_radix name token hash)
    set(path "${root}/${name}.js")
    file(SHA256 "${path}" actual)
    file(READ "${path}" source)
    if(NOT actual STREQUAL hash OR NOT source MATCHES "negative:[\r\n]+  phase: parse[\r\n]+  type: SyntaxError")
        message(FATAL_ERROR "Incorrect pinned parse-negative fixture: ${path}")
    endif()
    string(FIND "${source}" "${token}" offset REVERSE)
    execute_process(COMMAND "${runner}" "${path}"
        RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 10)
    if(offset LESS 0 OR NOT status EQUAL 1 OR NOT out STREQUAL "" OR
       NOT err MATCHES "^SyntaxError at byte ${offset}: ")
        message(FATAL_ERROR "Unexpected result for ${name}: status=${status}, output=${out}, error=${err}")
    endif()
endfunction()

check_radix(S7.8.3_A6.1_T1 0x 01d2089310638f3ca289b808ef5c6d1dc9f08c6b6bdc6e8bfbf5389d6f9aafc8)
check_radix(S7.8.3_A6.2_T1 0xG b86e909498e91bc5ff23fd6d7ba67500d0114f0f00781ebe9a9a4f1059ac8997)
check_radix(binary-invalid-digit 0b2 497cf540a29de8280c08931c0142b34aab8d5aae0f78108393e7c02fd9c2b943)
check_radix(binary-invalid-truncated 0b 831cd030540a182e06e59dac3e12f74d9b7dafbe3a2842de3af648f37b662a7e)
check_radix(octal-invalid-digit 0o8 eabf1f14e9cb59d585e6c703993883f81fee710fd53702731af862dd974747be)
check_radix(octal-invalid-truncated 0o a995268a8f2f49c1a137c2eb08b7d7c86716b7134113408c3898a28d4a7437cc)
