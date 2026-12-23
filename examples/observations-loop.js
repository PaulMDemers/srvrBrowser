// Score five observing hours: clear hours count twice.
let hour = 0;
let score = 0;
while (hour < 5) {
    const clear = hour % 2 === 0;
    if (clear) {
        score = score + 2;
    } else {
        score = score + 1;
    }
    hour = hour + 1;
}
score;
