const shutter = document.getElementById('shutter');
const report = document.getElementById('report');
const exposure = document.getElementById('exposure');
let remaining = 0;
let timer = 0;

function show(state, message) {
    report.className = state;
    report.textContent = message;
}

function countDown() {
    if (remaining === 0) {
        show('done', 'Complete');
        return;
    }
    show('count', remaining + (remaining === 1 ? ' second' : ' seconds'));
    timer = setTimeout(tick, 1000);
}

function tick() {
    remaining = remaining - 1;
    countDown();
}

shutter.addEventListener('change', function(event) {
    clearTimeout(timer);
    if (event.target.checked) {
        remaining = 5;
        countDown();
    } else {
        remaining = 0;
        show('idle', 'Ready');
    }
});

exposure.addEventListener('submit', function(event) {
    if (!shutter.checked || remaining > 0) {
        event.preventDefault();
        show('warning', shutter.checked ? 'Wait for the timer' : 'Start the timer first');
    }
});

show('idle', 'Ready');
