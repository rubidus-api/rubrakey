// custom.js — practise with a layout you paste or open. The text is read here, in this browser, and kept
//   only in this browser's localStorage so it is there next time.
(function () {
'use strict';
const P = window.Playground;
const $ = (id) => document.getElementById(id);
const src = $('src'), status = $('status'), ex = $('examples');
const KEY = 'rubrakey-pg-custom';
const STARTER = `rke 1.
rem 내 자판 — 고쳐서 [적용] (Ctrl+Enter) / edit, then Apply (Ctrl+Enter)
name 내 자판.
abbrev KOMY.
engine hangul.
jamo rsefaqtdwczxvg ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎ.
jamo REQTW ㄲㄸㅃㅆㅉ.
jamo kiujhynbmlop ㅏㅑㅓㅕㅗㅛㅜㅠㅡㅣㅐㅔ.
jamo OP ㅒㅖ.
combine mid ㅗㅏㅘ ㅗㅐㅙ ㅗㅣㅚ ㅜㅓㅝ ㅜㅔㅞ ㅜㅣㅟ ㅡㅣㅢ.
combine jong ㄱㅅㄳ ㄴㅈㄵ ㄴㅎㄶ ㄹㄱㄺ ㄹㅁㄻ ㄹㅂㄼ ㄹㅅㄽ ㄹㅌㄾ ㄹㅍㄿ ㄹㅎㅀ ㅂㅅㅄ.
`;

function esc(s) { return String(s).replace(/[&<>]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;' })[c]); }
function lineStartOffset(text, line) {
  let at = 0;
  for (let i = 1; i < line && at >= 0; i++) { at = text.indexOf('\n', at); if (at >= 0) at++; }
  return Math.max(0, at);
}
function apply(focus) {
  const text = src.value;
  localStorage.setItem(KEY, text);
  const r = P.parse(text);
  if (!r.ok) {
    const e = r.error;
    const where = e.line ? P.t('errAt').replace('{l}', e.line).replace('{c}', e.col) + ': ' : '';
    status.innerHTML = `<div class="err">${esc(where)}${esc(e.message)} [${esc(e.code)}]${e.help ? '\n  ' + esc(e.help) : ''}</div>`;
    if (e.line && focus) {
      const a = lineStartOffset(text, e.line) + Math.max(0, e.col - 1);
      src.focus();
      src.setSelectionRange(a, a + 1);
    }
    P.setLayout(null);
    return;
  }
  status.innerHTML = `<div class="okmsg">✓ ${esc(P.t('loaded'))}: ${esc(r.layout.name || '—')}</div>`;
  P.setLayout(r.layout);
  if (focus) $('practice').focus();
}

ex.innerHTML = `<option value="">${esc(P.t('examplePick'))}</option>` + window.RKE_LAYOUTS.map((x, i) => `<option value="${i}">${esc(x.file)}</option>`).join('');
ex.addEventListener('change', () => {
  if (ex.value === '') return;
  src.value = window.RKE_LAYOUTS[+ex.value].text;
  ex.value = '';
  apply(true);
});
$('apply').addEventListener('click', () => apply(true));
src.addEventListener('keydown', (ev) => { if (ev.key === 'Enter' && (ev.ctrlKey || ev.metaKey)) { ev.preventDefault(); apply(true); } });
$('file').addEventListener('change', () => {
  const f = $('file').files[0];
  if (!f) return;
  if (f.size > 4 << 20) { status.innerHTML = '<div class="err">file too large</div>'; return; }
  const rd = new FileReader();
  rd.onload = () => { src.value = String(rd.result).replace(/^\uFEFF/, ''); apply(true); };
  rd.readAsText(f, 'utf-8');
});

P.init({ onLang: () => { ex.options[0].textContent = P.t('examplePick'); apply(false); } });
src.value = localStorage.getItem(KEY) || STARTER;
apply(false);
})();
