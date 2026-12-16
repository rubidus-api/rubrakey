// play.js — the typing playground's page: practice lines, the on-screen keyboard, the chord list.
//   The engine is rke.js (a port of RubraKey's own C engine). Nothing is sent anywhere: the page has no
//   network code; a layout you paste stays in this browser (localStorage) and nowhere else.
(function () {
'use strict';
const R = window.RKE;

// ── words ────────────────────────────────────────────────────────────────────
const T = {
  ko: {
    title: '루브라키 타자 연습장', navBuiltin: '기본 자판', navCustom: '내 자판', navManual: '루브라키 홈',
    leadBuiltin: '루브라키에 들어 있는 자판으로 연습합니다. 아래 칸을 누르고 치세요. 운영체제의 입력기는 영어로 두면 편합니다.',
    leadCustom: '자판 원본(.rke) 글을 붙여 넣거나 파일을 열면, 그 자판대로 연습할 수 있습니다. 글은 이 브라우저 밖으로 나가지 않습니다.',
    layout: '자판', focus: '여기를 누르고 치세요', speed: '속도', perMin: '자/분', accuracy: '정확도', lines: '마친 줄',
    layer: '층', next: '다음 글자', skip: '다른 문장', mine: '내 문장으로 연습', mineHelp: '한 줄에 한 문장씩 적으세요. 비우면 기본 문장을 씁니다.',
    apply: '적용', open: '파일 열기', example: '예제 넣기', examplePick: '— 루브라키 자판 —', loaded: '읽었습니다',
    dict: '사전 자판(engine dict)은 사전이 있어야 해서 이 연습장에서는 칠 수 없습니다. 루브라키에서 써 보세요.',
    chords: '이 층의 조합', hold: '길게', keyFlash: '보낸 키', ptrFlash: '마우스 동작',
    kindHangul: '한글 자판', kindStatic: '글자 자판', kindChord: '조합 자판', kindFront: '조합 + 한글',
    errAt: '줄 {l}, 칸 {c}', privacy: '이 쪽은 아무 데도 접속하지 않습니다. 자판 글은 이 브라우저에만 남습니다.',
    source: '루브라키 저장소', format: '.rke 형식', engineNote: '연습장의 엔진은 입력기의 C 엔진을 옮긴 것이고, 같은 키를 쳐서 같은 글이 나오는지 시험으로 견줍니다.',
    fix: '틀린 글자를 지우세요', noHint: '', shiftHint: '⇧',
    outTitle: '자판이 내보낸 것', outMods: '수식키', outSent: '보낸 키', outPad: '마우스',
    outPadNote: '진짜 마우스는 움직이지 않습니다. 자판이 보낸 마우스 동작을 여기에 보여 줍니다.',
    modPending: '다음 키에', modHeld: '누르는 중', none: '없음',
    btnLeft: '왼쪽 클릭', btnRight: '오른쪽 클릭', btnMiddle: '가운데 클릭', btnDown: '누름', btnUp: '뗌', btnDrag: '끌기',
    wheel: '휠', move: '이동',
  },
  en: {
    title: 'RubraKey typing playground', navBuiltin: 'Shipped layouts', navCustom: 'Your layout', navManual: 'RubraKey home',
    leadBuiltin: 'Practise with the layouts RubraKey ships. Click the box below and type. Leave your system input method on English.',
    leadCustom: 'Paste a layout source (.rke) or open a file, then practise with that layout. The text never leaves this browser.',
    layout: 'Layout', focus: 'Click here and type', speed: 'Speed', perMin: 'chars/min', accuracy: 'Accuracy', lines: 'Lines done',
    layer: 'Layer', next: 'Next', skip: 'Another line', mine: 'Practise your own text', mineHelp: 'One sentence per line. Leave empty for the built-in lines.',
    apply: 'Apply', open: 'Open file', example: 'Insert example', examplePick: '— RubraKey layouts —', loaded: 'Loaded',
    dict: 'Dictionary layouts (engine dict) need their dictionary, so they cannot be typed here. Try it in RubraKey.',
    chords: 'Chords on this layer', hold: 'hold', keyFlash: 'Key sent', ptrFlash: 'Pointer',
    kindHangul: 'Hangul layout', kindStatic: 'Character layout', kindChord: 'Chord layout', kindFront: 'Chords + Hangul',
    errAt: 'line {l}, column {c}', privacy: 'This page connects to nothing. Your layout text stays in this browser.',
    source: 'RubraKey repository', format: '.rke format', engineNote: "The engine here is a port of the IME's C engine; a test types the same keys into both and compares the text.",
    fix: 'Delete the wrong letters', noHint: '', shiftHint: '⇧',
    outTitle: 'What the layout sends', outMods: 'Modifiers', outSent: 'Keys sent', outPad: 'Mouse',
    outPadNote: 'Your real mouse does not move; the pointer actions the layout sends are shown here.',
    modPending: 'next key', modHeld: 'held', none: 'none',
    btnLeft: 'left click', btnRight: 'right click', btnMiddle: 'middle click', btnDown: 'down', btnUp: 'up', btnDrag: 'drag',
    wheel: 'wheel', move: 'move',
  },
};
const LINES = {
  ko: [
    '바람이 불면 나뭇잎이 조용히 흔들린다', '오늘 저녁에는 따뜻한 국수를 먹고 싶다', '작은 습관이 모여 큰 변화를 만든다',
    '비 오는 날에는 창밖을 보며 차를 마신다', '맑은 하늘 아래 아이들이 뛰어논다', '읽고 싶은 책이 책상 위에 쌓여 있다',
    '값진 경험은 쉽게 잊히지 않는다', '닭이 울기 전에 길을 나섰다', '서두르지 않아도 늦지 않는다', '꽃잎 위에 이슬이 맺혔다',
    '한글은 소리를 적는 글자다', '손에 맞는 자판을 찾아보세요', '천천히 정확하게 치면 빨라진다', '물결 위로 햇빛이 반짝인다',
    '외워서 치지 말고 손이 기억하게 하자', '훌륭한 요리는 좋은 재료에서 시작된다', '밤새 내린 눈이 온 마을을 덮었다',
  ],
  en: [
    'small steps every day lead somewhere new', 'a calm mind types faster than a hurried one', 'keep your eyes on the text and trust your fingers',
    'write the layout you want and learn it here', 'every key has a place and every place a key', 'light rain fell on the quiet street',
    'practice a little and rest a little', 'the river bends where the old bridge stands', 'good habits grow from patient work',
    'a warm cup of tea on a cold morning', 'she packed a map, a lamp and a book', 'quiet hands make fewer mistakes',
  ],
};
let lang = (new URLSearchParams(location.search).get('lang') || localStorage.getItem('rubrakey-pg-lang') || (navigator.language || 'en')).slice(0, 2) === 'ko' ? 'ko' : 'en';
const t = (k) => T[lang][k];

// ── the US keyboard ─────────────────────────────────────────────────────────
const CODE = {};   // event.code → [unshifted, shifted]
const ROWS = [
  ['`~', '1!', '2@', '3#', '4$', '5%', '6^', '7&', '8*', '9(', '0)', '-_', '=+', ['Backspace', '⌫', 'wide2']],
  [['Tab', '⇥', 'wide1'], 'qQ', 'wW', 'eE', 'rR', 'tT', 'yY', 'uU', 'iI', 'oO', 'pP', '[{', ']}', '\\|'],
  [['CapsLock', '', 'wide2'], 'aA', 'sS', 'dD', 'fF', 'gG', 'hH', 'jJ', 'kK', 'lL', ';:', '\'"', ['Enter', '⏎', 'wide2']],
  [['ShiftLeft', '⇧', 'wide3'], 'zZ', 'xX', 'cC', 'vV', 'bB', 'nN', 'mM', ',<', '.>', '/?', ['ShiftRight', '⇧', 'wide3']],
  [['Space', '', 'space']],
];
const CODE_OF_CHAR = { '`': 'Backquote', '-': 'Minus', '=': 'Equal', '[': 'BracketLeft', ']': 'BracketRight', '\\': 'Backslash', ';': 'Semicolon', "'": 'Quote', ',': 'Comma', '.': 'Period', '/': 'Slash' };
for (const row of ROWS) for (const k of row) {
  if (Array.isArray(k)) continue;
  const c = k[0], code = c >= 'a' && c <= 'z' ? 'Key' + c.toUpperCase() : c >= '0' && c <= '9' ? 'Digit' + c : CODE_OF_CHAR[c];
  CODE[code] = [k[0], k[1]];
}
CODE.Space = [' ', ' '];

// ── state ───────────────────────────────────────────────────────────────────
const $ = (id) => document.getElementById(id);
let layout = null, session = null, timer = 0, t0 = performance.now(), clock = 0;   // clock: the last time the engine saw
let target = '', lineStart = 0, typedKeys = 0, done = 0, totalChars = 0, totalOk = 0, totalMs = 0;
let own = [];
const downCodes = new Map();   // event.code → the character its key-down typed
let shiftDown = false;
const now = () => Math.round(performance.now() - t0);

function linesFor(L) {
  if (own.length) return own;
  return L && (L.kind === 'hangul') ? LINES.ko : LINES.en;
}
function newLine() {
  const ls = linesFor(layout);
  let next = target;
  for (let i = 0; i < 8 && next === target; i++) next = ls[Math.floor(Math.random() * ls.length)];
  target = next;
  if (session) { session.commit(); session.doc = ''; session.keyLog = []; }
  lineStart = 0; typedKeys = 0;
  render();
}

function setLayout(L) {
  layout = L;
  if (session) session.releaseAll();
  session = L && L.kind !== 'dict' ? new R.Session(L) : null;
  clock = now();
  target = '';
  newLine();
  buildKeyboard();
  outReset();
  renderInfo();
}

// ── hints: which keys make the next character ───────────────────────────────
const HANGUL0 = 0xAC00;
function decompose(ch) {
  const c = ch.charCodeAt(0) - HANGUL0;
  if (c < 0 || c >= 11172) return null;
  return [Math.floor(c / 588), Math.floor((c % 588) / 28), c % 28];
}
function hangulKeys(L, type, idx) {   // [ [keys…] per jamo step ] using the layout's keys and combine rules
  const hl = L.hangul;
  const find = (ty, ix) => {
    const out = [];
    for (let k = 33; k < 127; k++) {
      const r = hl.keymap[k];
      if (!r) continue;
      if (r.t === ty && r.i === ix) out.push(String.fromCharCode(k));
    }
    return out;
  };
  const viaCho = (ty, ix) => {   // two-set: a final consonant is typed as the initial of the same letter
    if (!hl.dubeol || ty !== 3) return [];
    const jamo = R.JONG[ix], ci = R.CHO.indexOf(jamo);
    return ci >= 0 ? find(1, ci) : [];
  };
  const one = (ty, ix) => {
    let k = find(ty, ix);
    if (!k.length) k = viaCho(ty, ix);
    if (!k.length && hl.dubeol && ty === 1) k = [];
    return k;
  };
  const steps = (ty, ix, depth) => {
    const k = one(ty, ix);
    if (k.length || depth > 2) return [[ty, ix, k]];
    for (const c of hl.combines) if (c.t === ty && c.r === ix) return steps(ty, c.a, depth + 1).concat(steps(ty, c.b, depth + 1));
    return [[ty, ix, []]];
  };
  return steps(type, idx, 0);
}
function jamoChar(ty, ix) { return ty === 1 ? R.CHO[ix] : ty === 2 ? R.JUNG[ix] : R.JONG[ix]; }
function chordFor(L, text) {   // the chords that give this text, on any layer
  const out = [];
  for (const e of L.chord.chords) if ((e.act === 'text' || e.act === 'symbol') && e.text === text) out.push(e);
  return out;
}
function hintFor(ch) {
  if (!layout || !ch) return [];
  const L = layout;
  if (L.kind === 'static') {
    for (let k = 33; k < 127; k++) { const c = String.fromCharCode(k); if ((L.charMap[c] !== undefined ? L.charMap[c] : c) === ch) return [{ label: ch, keys: [c] }]; }
    return ch === ' ' ? [{ label: '␣', keys: [' '] }] : [];
  }
  if (L.kind === 'chord') {
    const es = chordFor(L, ch);
    return es.length ? [{ label: ch === ' ' ? '␣' : ch, chord: es[0] }] : [];
  }
  if (L.kind === 'hangul') {
    const d = decompose(ch);
    if (!d) {
      if (L.chord) { const es = chordFor(L, ch); if (es.length) return [{ label: ch === ' ' ? '␣' : ch, chord: es[0] }]; }
      const ck = L.hangul.chars.indexOf(ch);   // a char key (3-set digits on shifted keys)
      if (ck > 0) return [{ label: ch, keys: [String.fromCharCode(ck)] }];
      return ch === ' ' ? [{ label: '␣', keys: [' '] }] : [{ label: ch, keys: [ch] }];
    }
    const parts = [[1, d[0]], [2, d[1]]];
    if (d[2]) parts.push([3, d[2]]);
    const out = [];
    for (const [ty, ix] of parts) {
      if (L.chord) {   // a chord front: the chords' jamo symbols (consonants as initials)
        const j = jamoChar(ty, ix);
        let es = chordFor(L, j);
        if (!es.length && ty === 3) {
          for (const c of L.hangul.combines) if (c.t === 3 && c.r === ix) { out.push(...hintJamo(L, 3, c.a), ...hintJamo(L, 3, c.b)); es = null; break; }
          if (es === null) continue;
        }
        if (!es.length && ty === 2) {
          for (const c of L.hangul.combines) if (c.t === 2 && c.r === ix) { out.push(...hintJamo(L, 2, c.a), ...hintJamo(L, 2, c.b)); es = null; break; }
          if (es === null) continue;
        }
        out.push(es && es.length ? { label: j, chord: es[0] } : { label: j, keys: [] });
        continue;
      }
      for (const [sty, six, keys] of hangulKeys(L, ty, ix)) out.push({ label: jamoChar(sty, six), keys });
    }
    return out;
  }
  return [];
}
function hintJamo(L, ty, ix) {
  const j = jamoChar(ty, ix);
  const es = chordFor(L, j);
  return [es.length ? { label: j, chord: es[0] } : { label: j, keys: [] }];
}
function chordKeysText(e) { return Array.from(e.keys).map((k) => (k === ' ' ? '␣' : k)).join(''); }

// ── drawing ─────────────────────────────────────────────────────────────────
function esc(s) { return s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]); }
function render() {
  const tg = $('target'), ty = $('typed');
  if (!session) { tg.textContent = layout && layout.kind === 'dict' ? t('dict') : ''; ty.innerHTML = ''; $('hint').innerHTML = ''; return; }
  const doc = session.doc, pre = session.preedit;
  const tc = Array.from(target), dc = Array.from(doc);
  let html = '';
  for (let i = 0; i < tc.length; i++) {
    let cls = '';
    if (i < dc.length) cls = dc[i] === tc[i] ? 'ok' : 'bad';
    else if (i === dc.length) cls = 'cur';
    html += `<span class="${cls}">${esc(tc[i])}</span>`;
  }
  tg.innerHTML = html;
  ty.innerHTML = esc(doc).replace(/\n/g, '⏎') + (pre ? `<span class="pre">${esc(pre)}</span>` : '') + '<span class="caret"></span>';
  // the next character: the first one not yet right (a composing syllable counts as on its way)
  let at = 0;
  while (at < dc.length && dc[at] === tc[at]) at++;
  const next = at === dc.length ? tc[at] : '';
  const hs = next ? hintFor(next) : [];
  if (at < dc.length) { $('hint').innerHTML = `${t('fix')} <kbd>⌫</kbd>`; }
  else $('hint').innerHTML = next ? `${t('next')}: <b>${esc(next === ' ' ? '␣' : next)}</b> &nbsp; ` + hs.map((h) => {
    if (h.chord) return `${esc(h.label)} <kbd>${esc(chordKeysText(h.chord))}</kbd>${h.chord.layer ? ` <span class="badge">${esc(layout.chord.layers[h.chord.layer])}</span>` : ''}${h.chord.isHold ? ` <span class="badge">${t('hold')}</span>` : ''}`;
    return `${esc(h.label)} ${h.keys.slice(0, 2).map((k) => `<kbd>${esc(k === ' ' ? '␣' : k)}</kbd>`).join(' ')}`;
  }).join(' · ') : '';
  // keyboard: held keys, hint keys, faces for the current layer / shift
  const hintKeys = new Set();
  for (const h of hs) { if (h.keys) h.keys.slice(0, 1).forEach((k) => hintKeys.add(R.physOf(k))); if (h.chord) for (const k of h.chord.keys) hintKeys.add(R.physOf(k)); }
  const held = new Set(Array.from(downCodes.values()).map((c) => R.physOf(c)));
  for (const el of document.querySelectorAll('.kc[data-k]')) {
    const k = el.dataset.k;
    el.classList.toggle('down', held.has(k));
    el.classList.toggle('hint', hintKeys.has(k) && !held.has(k));
  }
  for (const el of document.querySelectorAll('.kc[data-code]')) el.classList.toggle('down', downCodes.has(el.dataset.code));
  renderFaces();
  renderStats();
  renderChords(hs);
}
function renderFaces() {
  if (!layout) return;
  for (const el of document.querySelectorAll('.kc[data-k]')) {
    const k = el.dataset.k, sh = el.dataset.s;
    const face = el.querySelector('.f'), shf = el.querySelector('.sh');
    if (layout.kind === 'chord' || (layout.kind === 'hangul' && layout.chord)) {
      // a chord key shows what tapping it alone gives on the current layer
      const cl = layout.chord, bit = cl.keyBit[k];
      let lbl = '';
      if (bit !== undefined) {
        const li = session && session.kb ? session.kb.eff() : 0;
        const e = cl.chords.find((x) => x.layer === li && !x.isHold && x.mask === (1 << bit) >>> 0);
        lbl = e ? R.actionLabel(layout, e) : '·';
        if (lbl.length > 3) lbl = lbl.slice(0, 3);
      }
      face.textContent = lbl;
      shf.textContent = '';
      el.classList.toggle('chordkey', layout.chord.keyBit[k] !== undefined);
      continue;
    }
    const a = R.keyFace(layout, shiftDown ? sh : k), b = shiftDown ? '' : R.keyFace(layout, sh);
    face.textContent = a === (shiftDown ? sh : k) && layout.kind === 'hangul' ? '' : a;
    shf.textContent = b && b !== sh && b !== a ? b : '';
    el.classList.remove('chordkey');
  }
}
function renderStats() {
  const ms = totalMs + (lineStart ? now() - lineStart : 0);
  const dc = session ? Array.from(session.doc) : [];
  const tc = Array.from(target);
  let okNow = 0; for (let i = 0; i < dc.length && i < tc.length; i++) if (dc[i] === tc[i]) okNow++;
  const okAll = totalOk + okNow, typedAll = totalChars + dc.length;
  const cpm = ms > 1500 ? Math.round(okAll / (ms / 60000)) : 0;
  $('speed').textContent = cpm;
  $('acc').textContent = typedAll ? Math.round((100 * okAll) / typedAll) + '%' : '—';
  $('done').textContent = done;
  const lay = session && session.kb ? session.layerName() : '';
  $('layerBox').hidden = !lay;
  $('layer').textContent = lay;
}
function renderChords(hs) {
  const box = $('chordsCard');
  if (!layout || !layout.chord || !session || !session.kb) { box.hidden = true; return; }
  box.hidden = false;
  const kb = session.kb, li = kb.eff();
  const next = new Set(hs.filter((h) => h.chord).map((h) => h.chord));
  const es = layout.chord.chords.filter((e) => e.layer === li).slice().sort((a, b) => a.keys.length - b.keys.length || (a.isHold - b.isHold) || a.keys.localeCompare(b.keys));
  $('chordsTitle').textContent = `${t('chords')} — ${layout.chord.layers[li]}`;
  $('chords').innerHTML = es.map((e) => `<div class="${next.has(e) ? 'next' : ''}"><span><kbd>${esc(chordKeysText(e))}</kbd>${e.isHold ? ` <span class="hold">${t('hold')}</span>` : ''}</span><span>${esc(R.actionLabel(layout, e))}</span></div>`).join('');
}
function renderInfo() {
  const L = layout;
  if (!L) { $('info').textContent = ''; return; }
  const kind = L.kind === 'hangul' ? (L.chord ? t('kindFront') : t('kindHangul')) : L.kind === 'static' ? t('kindStatic') : L.kind === 'chord' ? t('kindChord') : 'dict';
  const lic = L.meta && L.meta.license ? ' · ' + L.meta.license : '';
  $('info').textContent = `${L.name || '—'} (${L.abbrev || '—'}) · ${kind}${lic}`;
}
function buildKeyboard() {
  const kb = $('kbd');
  kb.innerHTML = '';
  for (const row of ROWS) {
    const r = document.createElement('div'); r.className = 'krow';
    for (const k of row) {
      const el = document.createElement('div'); el.className = 'kc';
      if (Array.isArray(k)) { el.dataset.code = k[0]; el.classList.add(k[2]); el.innerHTML = `<span class="f">${esc(k[1])}</span>`; if (k[0] === 'Space' && layout && layout.chord && layout.chord.keyBit[' '] !== undefined) { el.dataset.k = ' '; el.dataset.s = ' '; el.innerHTML = '<span class="us"></span><span class="f"></span><span class="sh"></span>'; } }
      else { el.dataset.k = k[0]; el.dataset.s = k[1]; el.innerHTML = `<span class="us">${esc(k[0])}</span><span class="f"></span><span class="sh"></span>`; }
      r.appendChild(el);
    }
    kb.appendChild(r);
  }
  renderFaces();
}
let flashTimer = 0;
function flash(text) {
  $('flash').innerHTML = text ? `<span class="badge">${esc(text)}</span>` : '';
  clearTimeout(flashTimer);
  if (text) flashTimer = setTimeout(() => { $('flash').innerHTML = ''; }, 1600);
}

// ── what the layout sends: modifiers, keys, pointer (shown only; nothing really moves) ──────────
const MODS = [[12, 'Ctrl'], [3, 'Shift'], [48, 'Alt'], [192, 'Win']];
const SENT_MAX = 10;
const pad = { x: 0.5, y: 0.5, scroll: [0, 0], drag: false, raf: 0, last: 0, since: 0 };
function keyName(vk, mods) {
  let n = R.VKNAME[vk] || (vk >= 0x30 && vk <= 0x5A ? String.fromCharCode(vk) : '#' + vk);
  if (n.length > 1) n = n[0].toUpperCase() + n.slice(1);
  return R.modLabel(mods) + n;
}
// a key worth showing: one that does not just type its letter (Ctrl+C, arrows, F5, Backspace, Enter …)
const plainKey = (vk, mods) => !(mods & ~3) && ((vk >= 0x41 && vk <= 0x5A) || (vk >= 0x30 && vk <= 0x39) || vk === 0x20);
function outReset() {
  const card = $('outCard');
  if (!card) return;
  const on = !!(layout && layout.chord);
  card.hidden = !on;
  $('sent').innerHTML = `<span class="meta">${esc(t('none'))}</span>`;
  pad.x = 0.5; pad.y = 0.5; pad.scroll = [0, 0]; pad.drag = false;
  $('padState').textContent = '';
  drawPad();
  outMods();
}
function outMods() {
  if (!$('outCard') || !session) return;
  const st = session.modState();
  $('mods').innerHTML = MODS.map(([bits, n]) => {
    const cls = st.held & bits ? 'mod held' : st.pending & bits ? 'mod pending' : 'mod';
    const tip = st.held & bits ? t('modHeld') : st.pending & bits ? t('modPending') : '';
    return `<span class="${cls}" title="${esc(tip)}">${n}${tip ? ` <small>${esc(tip)}</small>` : ''}</span>`;
  }).join('');
}
function outSent(list) {
  const box = $('sent');
  if (box.querySelector('.meta')) box.innerHTML = '';
  for (const [vk, mods] of list) {
    if (plainKey(vk, mods)) continue;
    const el = document.createElement('kbd');
    el.className = 'sentkey new';
    el.textContent = keyName(vk, mods);
    box.prepend(el);
    setTimeout(() => el.classList.remove('new'), 400);
  }
  while (box.children.length > SENT_MAX) box.lastChild.remove();
}
function drawPad() {
  const dot = $('dot');
  if (!dot) return;
  dot.style.left = (pad.x * 100).toFixed(2) + '%';
  dot.style.top = (pad.y * 100).toFixed(2) + '%';
  dot.classList.toggle('drag', pad.drag);
  $('pad').style.backgroundPosition = `${pad.scroll[0]}px ${pad.scroll[1]}px`;
}
function padMove(dx, dy) {   // engine units are screen pixels; the pad is a small screen
  const w = $('pad').clientWidth || 300, h = $('pad').clientHeight || 160;
  pad.x = Math.min(0.97, Math.max(0.02, pad.x + dx / w));
  pad.y = Math.min(0.88, Math.max(0.03, pad.y + dy / h));
  if (dx || dy) padState(`${t('move')} ${dx > 0 ? '→' : dx < 0 ? '←' : ''}${dy > 0 ? '↓' : dy < 0 ? '↑' : ''}`);
}
function padWheel(wx, wy) {   // wheel: + is up / right
  pad.scroll[0] -= wx * 12; pad.scroll[1] += wy * 12;
  padState(`${t('wheel')} ${wy > 0 ? '↑' : wy < 0 ? '↓' : ''}${wx > 0 ? '→' : wx < 0 ? '←' : ''}`);
}
let padStateTimer = 0;
function padState(text) {
  $('padState').textContent = text;
  clearTimeout(padStateTimer);
  padStateTimer = setTimeout(() => { $('padState').textContent = pad.drag ? t('btnDrag') : ''; }, 900);
}
function padClick(btn, what) {   // what: 0 click, 1 down, 2 up, 3 drag toggle
  const names = [t('btnLeft'), t('btnRight'), t('btnMiddle')];
  if (what === 1) pad.drag = true;
  else if (what === 2) pad.drag = false;
  else if (what === 3) pad.drag = !pad.drag;
  const r = document.createElement('div');
  r.className = 'ripple b' + btn;
  r.style.left = $('dot').style.left; r.style.top = $('dot').style.top;
  $('pad').appendChild(r);
  setTimeout(() => r.remove(), 600);
  padState(what === 0 ? names[btn] : what === 3 ? t('btnDrag') : `${names[btn]} ${what === 1 ? t('btnDown') : t('btnUp')}`);
}
function outPointer(list) {
  for (const e of list) {
    if (e.act === 'ptrMove' || e.act === 'mouseMove') padMove(e.p1, e.p2);
    else if (e.act === 'ptrWheel') padWheel(e.p1, e.p2);
    else if (e.act === 'mouseWheel') padWheel(0, e.p1);
    else if (e.act === 'ptrBtn') padClick(e.p1, e.p2);
    else if (e.act === 'mouseBtn') padClick(e.p1, e.p2 === 1 ? 1 : e.p2 === 2 ? 2 : 0);
  }
  drawPad();
  padRun();
}
function padRun() {   // held pointer keys: keep moving (and speeding up) while the engine holds them
  if (pad.raf || !session) return;
  const v0 = session.ptrVector();
  if (!v0.some((x) => x)) return;
  pad.since = performance.now(); pad.last = pad.since;
  const step = (ts) => {
    const v = session ? session.ptrVector() : [0, 0, 0, 0];
    if (!v.some((x) => x)) { pad.raf = 0; return; }
    const dt = Math.min(50, ts - pad.last), speed = Math.min(6, 1 + (ts - pad.since) / 400);
    pad.last = ts;
    padMove(v[0] * speed * dt / 16, v[1] * speed * dt / 16);
    if (v[2] || v[3]) { pad.scroll[0] -= v[2] * dt / 4; pad.scroll[1] += v[3] * dt / 4; padState(`${t('wheel')} ${v[3] > 0 ? '↑' : v[3] < 0 ? '↓' : ''}${v[2] > 0 ? '→' : v[2] < 0 ? '←' : ''}`); }
    drawPad();
    pad.raf = requestAnimationFrame(step);
  };
  pad.raf = requestAnimationFrame(step);
}
function outUpdate() {
  if (!$('outCard') || !session) return;
  if (session.sent.length) { outSent(session.sent); session.sent = []; }
  if (session.ptrLog.length) { outPointer(session.ptrLog); session.ptrLog = []; }
  else padRun();
  outMods();
}

// ── typing ──────────────────────────────────────────────────────────────────
function schedule() {
  clearTimeout(timer);
  if (!session) return;
  const ms = session.nextTickMs(now());
  if (ms > 0) timer = setTimeout(() => { clock = session.advance(clock, now()); after(); }, ms);
}
function after() {
  if (!session) return;
  outUpdate();
  const panel = $('outCard') && !$('outCard').hidden;   // the panel shows keys and pointer; the badge is for the rest
  if (panel) { session.keyLog = []; session.lastPointer = null; }
  if (session.keyLog.length) {
    const [vk, mods] = session.keyLog[session.keyLog.length - 1];
    flash(`${t('keyFlash')}: ${R.modLabel(mods)}${R.VKNAME[vk] || String.fromCharCode(vk)}`);
    session.keyLog = [];
  }
  if (session.lastPointer) { flash(`${t('ptrFlash')}: ${session.lastPointer.act}`); session.lastPointer = null; }
  const full = session.doc + session.preedit;
  const nl = session.doc.indexOf('\n');
  if (nl >= 0 || (full === target && target)) {
    const line = nl >= 0 ? session.doc.slice(0, nl) : full;
    finishLine(line);
    return;
  }
  render();
  schedule();
}
function finishLine(line) {
  const dc = Array.from(line), tc = Array.from(target);
  let ok = 0; for (let i = 0; i < dc.length && i < tc.length; i++) if (dc[i] === tc[i]) ok++;
  totalOk += ok; totalChars += Math.max(dc.length, tc.length);
  if (lineStart) totalMs += now() - lineStart;
  if (ok === tc.length && dc.length === tc.length) done++;
  newLine();
  schedule();
}
function onKeyDown(ev) {
  if (ev.ctrlKey || ev.altKey || ev.metaKey) return;
  if (ev.key === 'Shift') { shiftDown = true; renderFaces(); return; }
  let ch = null;
  if (ev.code === 'Backspace') ch = '\b';
  else if (ev.code === 'Enter' || ev.code === 'NumpadEnter') ch = '\n';
  else if (CODE[ev.code]) ch = CODE[ev.code][ev.shiftKey ? 1 : 0];
  if (ch === null || !session) return;
  ev.preventDefault();
  if (ev.repeat && !(ch === '\b' && !session.kb)) return;
  if (!lineStart) lineStart = now();
  typedKeys++;
  const n = now();
  clock = session.advance(clock, n);
  downCodes.set(ev.code, ch);
  session.keyDown(ch, n);
  after();
}
function onKeyUp(ev) {
  if (ev.key === 'Shift') { shiftDown = false; renderFaces(); }
  const ch = downCodes.get(ev.code);
  if (ch === undefined || !session) return;
  downCodes.delete(ev.code);
  const n = now();
  clock = session.advance(clock, n);
  session.keyUp(ch, n);
  after();
}
function onBlur() {
  if (session) session.releaseAll();
  downCodes.clear(); shiftDown = false;
  render();
}

// ── page ────────────────────────────────────────────────────────────────────
function applyLang() {
  document.documentElement.lang = lang;
  for (const el of document.querySelectorAll('[data-t]')) el.textContent = t(el.dataset.t);
  for (const b of document.querySelectorAll('.lang button')) b.setAttribute('aria-pressed', String(b.dataset.lang === lang));
  document.title = t('title');
  for (const el of document.querySelectorAll('[data-home]')) el.setAttribute('href', `../${lang}/`);
  renderInfo();
  render();
}
function init(page) {
  for (const b of document.querySelectorAll('.lang button')) b.addEventListener('click', () => { lang = b.dataset.lang; localStorage.setItem('rubrakey-pg-lang', lang); applyLang(); if (page.onLang) page.onLang(); });
  const p = $('practice');
  p.addEventListener('keydown', onKeyDown);
  p.addEventListener('keyup', onKeyUp);
  p.addEventListener('blur', onBlur);
  $('skip').addEventListener('click', () => { newLine(); p.focus(); });
  const mine = $('mine');
  mine.value = localStorage.getItem('rubrakey-pg-own') || '';
  const useOwn = () => { own = mine.value.split('\n').map((s) => s.trim()).filter(Boolean); localStorage.setItem('rubrakey-pg-own', mine.value); };
  useOwn();
  mine.addEventListener('change', () => { useOwn(); newLine(); });
  window.addEventListener('keyup', (ev) => { if (ev.key === 'Shift') { shiftDown = false; renderFaces(); } });
  applyLang();
}

window.Playground = { init, setLayout, parse: R.parse, t: (k) => t(k), lang: () => lang, render };
})();
