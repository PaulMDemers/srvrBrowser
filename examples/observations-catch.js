// Explain why a field report cannot yet be produced.
function report(count) {
    if (count === 0) {
        throw {message: "No observations yet"};
    }
    return "Observations: " + count;
}
let message = "";
try {
    message = report(0);
} catch (problem) {
    message = problem.message;
}
message;
