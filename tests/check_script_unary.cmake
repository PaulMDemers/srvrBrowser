if(NOT DEFINED runner OR NOT DEFINED root)
    message(FATAL_ERROR "Pass -Drunner and -Droot")
endif()

# This test-only adapter implements the sameValue and ReferenceError checks
# used by these fixtures, plus String for their primitive inputs. It is not a
# general Test262 harness. The count proves each expected assertion ran.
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
function String(value) { return '' + value; }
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

# Pinned object-initializer fixtures: shorthand lookup and computed keys.
check_unary(object prop-def-id-get-error 085d575d5abac3f61932b7a9a1dac26db24ea5af96b1cff4f598aa8a74712b0b 1)
check_unary(object cpn-obj-lit-computed-property-name-from-identifier e763fd77f5db9747545cdc09f5ab98e29bf210ab42e9b8780bac31ef23102e0f 2)
check_unary(object cpn-obj-lit-computed-property-name-from-numeric-literal 90281f17299bf5b3895fb2d169df1b0d569f8db957f17ef6c1b77c908a37afa6 2)
check_unary(object cpn-obj-lit-computed-property-name-from-null 8e5f15fc7b53847bd2dbaf7d4127df3a02e034df5f215ab2d53dc06070557dbd 2)
check_unary(object cpn-obj-lit-computed-property-name-from-assignment-expression-assignment ebe2d168cdc07ee107b5a5dc322f6f2cc3b65078a71e0f7bb43922bf3f398175 3)
