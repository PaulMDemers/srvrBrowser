// Mark the report as waiting until its observation controls are available.
queueMicrotask(function() {
    let report = document.getElementById('report');
    if (typeof reportText === 'undefined') {
        report.className = 'pending';
        report.textContent = 'Pending';
    } else {
        report.textContent = 'Controls already loaded';
    }
});
