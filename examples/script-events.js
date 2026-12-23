// A checkbox first acknowledges the observation, then completes the report.
function finishReport() {
    let report = document.getElementById('report');
    report.className = 'complete';
    report.textContent = 'Complete';
}
function prepareReport() {
    let report = document.getElementById('report');
    report.textContent = 'Preparing';
    queueMicrotask(finishReport);
}
function changed() {
    let report = document.getElementById('report');
    report.className = 'accepted';
    report.textContent = 'Accepted';
    setTimeout(prepareReport, 25);
    return false;
}
function scheduleAgain() { setTimeout(prepareReport, 25); }
function reportText() { return document.getElementById('report').textContent; }
document.getElementById('moon').addEventListener('change', changed);
changed = 0;
