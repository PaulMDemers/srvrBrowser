// Give a field observation a short label after updating it through an alias.
function describe(observation) {
    return observation.title + " " + observation.count;
}
let observation = {title: "Night", count: 2};
let alias = observation;
alias.count = alias.count + 1;
describe(observation);
