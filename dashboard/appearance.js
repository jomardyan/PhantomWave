// The header controls work in the offline preview and on the Wi-Fi setup page.
(() => {
  const root = document.documentElement;
  const button = document.getElementById('appearanceButton');
  const scheme = matchMedia('(prefers-color-scheme: dark)');
  const options = {theme: ['light', 'dark', 'system'], contrast: ['low', 'standard', 'high']};
  const choices = {theme: 'system', contrast: 'standard'};
  const paths = {
    light: 'M16.5 12a4.5 4.5 0 1 1-9 0 4.5 4.5 0 1 1 9 0M12 2v2m0 16v2M2 12h2m16 0h2M5 5l1.5 1.5m11 11L19 19M5 19l1.5-1.5m11-11L19 5',
    dark: 'M20.9 14.2A9.2 9.2 0 0 1 9.8 3.1a8.3 8.3 0 1 0 11.1 11.1Z',
    system: 'M5 4h14a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2ZM12 17v3m-4 0h8',
    close: 'M6 6l12 12M6 18 18 6'
  };
  const icon = key => `<svg aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor"
    stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="${paths[key]}"/></svg>`;
  const title = value => value[0].toUpperCase() + value.slice(1);
  const panel = document.createElement('div');
  panel.id = 'appearancePanel';
  panel.hidden = true;
  panel.setAttribute('role', 'dialog');
  panel.setAttribute('aria-labelledby', 'appearanceTitle');
  panel.innerHTML = `<div class="row"><strong id="appearanceTitle">Appearance</strong>
    <button type="button" aria-label="Close appearance">${icon('close')}</button></div>`;
  for (const [name, values] of Object.entries(options)) {
    try {
      const saved = localStorage.getItem('radar.' + name);
      if (values.includes(saved)) choices[name] = saved;
    } catch { /* Browser storage is optional. */ }
    const fields = values.map(value => `<label>
      <input type="radio" name="${name}" value="${value}">
      <span>${name === 'theme' ? icon(value) : ''}${title(value)}</span></label>`);
    panel.insertAdjacentHTML('beforeend', `<fieldset><legend>${title(name)}</legend>
      <div>${fields.join('')}</div></fieldset>`);
    panel.querySelector(`input[name="${name}"][value="${choices[name]}"]`).checked = true;
  }
  button.after(panel);
  button.setAttribute('aria-controls', panel.id);
  button.setAttribute('aria-haspopup', 'dialog');
  button.setAttribute('aria-expanded', 'false');
  button.setAttribute('aria-label', 'Appearance');

  function apply(notify) {
    const {theme: mode, contrast} = choices;
    const theme = mode === 'system' ? (scheme.matches ? 'dark' : 'light') : mode;
    root.dataset.theme = theme;
    root.dataset.contrast = contrast;
    button.innerHTML = icon(theme);
    button.title = `Appearance · ${title(theme)} · ${title(contrast)} contrast`;
    const meta = document.querySelector('meta[name="theme-color"]');
    if (meta) meta.content = getComputedStyle(document.body).backgroundColor;
    if (notify) {
      window.dispatchEvent(new CustomEvent('radarappearance', {detail: {theme, contrast, mode}}));
      window.dispatchEvent(new Event('resize'));
    }
  }
  apply(false);
  panel.addEventListener('change', ({target}) => {
    choices[target.name] = target.value;
    try { localStorage.setItem('radar.' + target.name, target.value); } catch {}
    apply(true);
  });
  function systemChanged() {
    if (choices.theme === 'system') apply(true);
  }
  if (scheme.addEventListener) scheme.addEventListener('change', systemChanged);
  else scheme.addListener(systemChanged);

  function close(restoreFocus) {
    panel.hidden = true;
    button.setAttribute('aria-expanded', 'false');
    if (restoreFocus) button.focus();
  }
  button.addEventListener('click', () => {
    if (!panel.hidden) return close(true);
    panel.hidden = false;
    button.setAttribute('aria-expanded', 'true');
    panel.querySelector('input:checked').focus({preventScroll: true});
  });
  panel.querySelector('button').addEventListener('click', () => close(true));
  function dismiss(event) {
    if (!panel.hidden && !panel.contains(event.target) && !button.contains(event.target)) close(false);
  }
  document.addEventListener('pointerdown', dismiss, true);
  document.addEventListener('focusin', dismiss);
  document.addEventListener('keydown', event => {
    if (!panel.hidden && event.key === 'Escape') {
      event.preventDefault();
      close(true);
    }
  });
})();
