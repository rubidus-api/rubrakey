// index.js — the shipped layouts page: pick one of window.RKE_LAYOUTS (layouts.js) and practise.
(function () {
'use strict';
const P = window.Playground;
const pick = document.getElementById('pick');
const parsed = window.RKE_LAYOUTS.map((x) => ({ file: x.file, r: P.parse(x.text) })).filter((x) => x.r.ok);
for (const x of parsed) {
  const o = document.createElement('option');
  o.value = x.file;
  o.textContent = `${x.r.layout.name} (${x.r.layout.abbrev})`;
  pick.appendChild(o);
}
const want = new URLSearchParams(location.search).get('layout') || localStorage.getItem('rubrakey-pg-layout');
if (want && parsed.some((x) => x.file === want)) pick.value = want;
const use = () => {
  const x = parsed.find((y) => y.file === pick.value) || parsed[0];
  localStorage.setItem('rubrakey-pg-layout', x.file);
  P.setLayout(x.r.layout);
};
pick.addEventListener('change', () => { use(); document.getElementById('practice').focus(); });
P.init({});
use();
})();
