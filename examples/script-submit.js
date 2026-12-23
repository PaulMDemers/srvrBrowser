if (typeof document !== 'object' || document === null ||
    typeof document.getElementById !== 'function') {
    throw 'A document lookup host is required';
}
let form = document.getElementById('observation');
let moon = document.getElementById('moon');
let record = document.getElementById('record');
let report = document.getElementById('report');
if (form === null || typeof form.addEventListener !== 'function' ||
    moon === null || record === null || report === null) {
    throw 'Observation controls are unavailable';
}

form.addEventListener('submit', function(event) {
    if (typeof event !== 'object' || event === null || event.type !== 'submit' ||
        typeof event.preventDefault !== 'function') {
        throw 'A submit event host is required';
    }
    if (event.submitter === record) {
        if (!moon.checked) {
            report.className = 'required';
            report.textContent = 'Confirm observation';
            return void event.preventDefault();
        } else {
            report.className = 'complete';
            report.textContent = 'Ready to record';
        }
    }
});
