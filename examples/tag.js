const tag = document.getElementById('tag');
const count = document.getElementById('count');
const hint = count.textContent;

tag.addEventListener('input', function() {
    const used = tag.value.length;
    if (used === 0) {
        count.className = 'hint';
        count.textContent = hint;
    } else if (used < tag.minLength) {
        count.className = 'warning';
        count.textContent = 'Add ' + (tag.minLength - used) + ' more';
    } else if (used > tag.maxLength) {
        count.className = 'warning';
        count.textContent = 'Remove ' + (used - tag.maxLength);
    } else {
        count.className = 'hint';
        count.textContent = used + ' of ' + tag.maxLength + ' used';
    }
});
