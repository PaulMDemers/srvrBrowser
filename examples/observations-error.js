// Report a missing observation without exposing the engine's diagnostic text.
let message = "";
try {
    message = observation.title;
} catch (problem) {
    message = "Cannot show report: " + problem.name;
}
message;
