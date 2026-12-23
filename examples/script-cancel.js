// Require a second click to confirm the proposed observation.
let awaitingConfirmation = true;
function confirmObservation(event) {
    if (awaitingConfirmation) {
        awaitingConfirmation = false;
        if (event.target === document.getElementById('moon') && event.target.checked) {
            event.preventDefault();
        }
    }
    return false;
}
document.getElementById('moon').addEventListener('click', confirmObservation);
