// Convert clear observing hours into points for a short field report.
function scoreHours(clear, cloudy) {
    let points = clear * 3;
    points = points + cloudy;
    return points;
}
let clearHours = 3;
let cloudyHours = 3;
scoreHours(clearHours, cloudyHours);
