// Score five observing hours: clear hours count twice.
let score = 0;
for (let hour = 0; hour < 5; hour++) {
    const clear = hour % 2 === 0;
    if (clear) {
        score += 2;
    } else {
        score += 1;
    }
}
score;
