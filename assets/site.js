for (const c of document.querySelectorAll('.cmp')) c.querySelector('input').addEventListener('input', e => c.style.setProperty('--x', e.target.value + '%'))
const mine = /Linux|CrOS/.test(navigator.userAgent) && !/Android/.test(navigator.userAgent) ? 'linux' : 'windows'
for (const a of document.querySelectorAll('[data-os]')) a.classList.toggle('other', a.dataset.os !== mine)
