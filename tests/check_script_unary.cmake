if(NOT DEFINED runner OR NOT DEFINED root)
    message(FATAL_ERROR "Pass -Drunner and -Droot")
endif()

# This test-only adapter implements string sameValue and the specific
# ReferenceError assertions used by these fixtures. It is not a general
# Test262 harness. The count proves every expected assertion actually ran.
set(adapter [=[
let assertionCount = 0;
function sameValue(actual, expected, message) {
    if (actual !== expected) throw 1;
    assertionCount = assertionCount + 1;
}
let ReferenceError = {};
function throws(expected, callback) {
    let caught = false;
    try {
        callback();
    } catch (error) {
        if (expected !== ReferenceError || error.name !== 'ReferenceError') throw 1;
        caught = true;
    }
    if (!caught) throw 1;
    assertionCount = assertionCount + 1;
}
let assert = {sameValue: sameValue, throws: throws};
]=])

function(check_unary kind name expected_hash expected_count)
    set(path "${root}/${kind}/${name}.js")
    file(SHA256 "${path}" actual_hash)
    if(NOT actual_hash STREQUAL expected_hash)
        message(FATAL_ERROR "Pinned fixture differs: ${path}")
    endif()
    file(READ "${path}" source)
    string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef nonce)
    set(combined "${CMAKE_CURRENT_BINARY_DIR}/test262-unary-${nonce}.js")
    file(WRITE "${combined}" "${adapter}\n${source}\nassertionCount;\n")
    execute_process(COMMAND "${runner}" "${combined}"
        RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 10)
    file(REMOVE "${combined}")
    if(NOT status EQUAL 0 OR NOT out STREQUAL "number: ${expected_count}\n" OR NOT err STREQUAL "")
        message(FATAL_ERROR "Unary fixture ${kind}/${name} failed: status=${status}, output=${out}, error=${err}")
    endif()
endfunction()

check_unary(typeof boolean 0371c4c1d78ccf033a3459ef6f750047a610ecfd8817d6998deeddb0e1c1dc83 2)
check_unary(typeof undefined 59342d4a6ebaecff6cbe8ac7d36d135bba9bf2c11ce27ee99db5fa017d378834 2)
check_unary(typeof unresolvable-reference f9445991aa1e367500c0a899dbe957244dc43bee958bb1f44832e0ddc96a95b2 1)
check_unary(typeof get-value-ref-err 9decfe11fe687e373f5bfe9a68b19f5799dd9164f8efa15241b60776caf09847 1)
check_unary(void S11.4.2_A2_T2 18d35bf10004f4bc3beb3e44c00b047101834f0b536aa9787a6b087a389df51f 1)
