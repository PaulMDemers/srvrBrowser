// Score five observing hours: clear hours count twice.
let hour = 0;
let score = 0;
while (hour < 5) {
    const clear = hour % 2 === 0;
    if (clear) {
        score += 2;
    } else {
        score += 1;
    }
    hour++;
}
score;
