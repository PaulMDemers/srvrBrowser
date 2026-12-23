const observation = document.getElementById('observation');
const target = document.getElementById('target');
const sky = document.getElementById('sky');
const report = document.getElementById('report');

function updateReport() {
    if (target.value === '' || sky.selectedIndex < 0) {
        report.className = 'warning';
        report.textContent = 'Choose a target';
    } else {
        report.className = 'ready';
        report.textContent = target.value;
        report.textContent += ' / ' + sky.value;
    }
}

target.addEventListener('input', updateReport);
sky.addEventListener('change', updateReport);
observation.addEventListener('submit', function(event) {
    if (target.value === '' || sky.selectedIndex < 0) {
        event.preventDefault();
        report.className = 'warning';
        report.textContent = 'Choose a target';
    } else {
        report.className = 'complete';
        report.textContent = 'Ready to record';
    }
});

updateReport();
