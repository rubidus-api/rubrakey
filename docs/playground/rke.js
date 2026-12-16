// rke.js — RubraKey .rke layouts in the browser: the parser, the Hangul automaton and the chord engine.
//   This is a port of the C sources (rke_parse.c, lowlay_check.c, lowlay_build.c, lowlay_chord.c,
//   chord_parse.c, chord_layout.c, fsm.c, hangul_layout.c, layout.c). A test types the same key scripts
//   into this file and into the C engine and compares the text they produce.
//   No network, no dependencies. Works in a browser (window.RKE) and in node (module.exports).
(function (root) {
'use strict';

// ── Hangul tables (layout.c) ─────────────────────────────────────────────────
const CHO = 'ㄱㄲㄴㄷㄸㄹㅁㅂㅃㅅㅆㅇㅈㅉㅊㅋㅌㅍㅎ';
const JUNG = 'ㅏㅐㅑㅒㅓㅔㅕㅖㅗㅘㅙㅚㅛㅜㅝㅞㅟㅠㅡㅢㅣ';
const JONG = '\0ㄱㄲㄳㄴㄵㄶㄷㄹㄺㄻㄼㄽㄾㄿㅀㅁㅂㅄㅅㅆㅇㅈㅊㅋㅌㅍㅎ';
const CONSONANTS = 'ㄱㄲㄳㄴㄵㄶㄷㄸㄹㄺㄻㄼㄽㄾㄿㅀㅁㅂㅃㅄㅅㅆㅇㅈㅉㅊㅋㅌㅍㅎ';
const CHO_TO_JONG = [1, 2, 4, 7, -1, 8, 16, 17, -1, 19, 20, 21, 22, -1, 23, 24, 25, 26, 27];
const JONG_TO_CHO = [-1, 0, 1, -1, 2, -1, -1, 3, 5, -1, -1, -1, -1, -1, -1, -1, 6, 7, -1, 9, 10, 11, 12, 14, 15, 16, 17, 18];
const SPLIT = { 3: [1, 9], 5: [4, 12], 6: [4, 18], 9: [8, 0], 10: [8, 6], 11: [8, 7], 12: [8, 9], 13: [8, 16], 14: [8, 17], 15: [8, 18], 18: [17, 9] };
const NONE = 0, T_CHO = 1, T_JUNG = 2, T_JONG = 3;
const S_EMPTY = 0, S_CHO = 1, S_JUNG = 2, S_CHO_JUNG = 3, S_CHO_JUNG_JONG = 4;

const choJamo = (i) => (i >= 0 && i < 19 ? CHO[i] : '');
const jungJamo = (i) => (i >= 0 && i < 21 ? JUNG[i] : '');
const jongJamo = (i) => (i > 0 && i < 28 ? JONG[i] : '');
const compose = (c, j, t) => (c < 0 || j < 0 ? '' : String.fromCharCode(0xAC00 + c * 588 + j * 28 + (t < 0 ? 0 : t)));
function splitJong(j) {
  if (SPLIT[j]) return SPLIT[j];
  return [0, j >= 0 && j < 28 ? JONG_TO_CHO[j] : -1];
}

// ── errors ───────────────────────────────────────────────────────────────────
class RkeError extends Error {
  constructor(code, msg, line, col, help) { super(msg); this.code = code; this.line = line || 0; this.col = col || 0; this.help = help || ''; }
}
const fail = (code, msg, tok, help) => { throw new RkeError(code, msg, tok ? tok.line : 0, tok ? tok.col : 0, help); };

// ── lexer (rke_parse.c Lex) ──────────────────────────────────────────────────
const WORD = 1, QUOTED = 2, DOT = 3, COMMA = 4;
const WORD_MAX = 511, SRC_MAX = 1 << 20, TOK_MAX = 200000;
const isSpace = (c) => c === ' ' || c === '\t' || c === '\n' || c === '\r' || c === '﻿';

function lex(src) {
  const out = [];
  let line = 1, lineStart = 0, i = 0;
  const push = (kind, s, col) => {
    if (out.length >= TOK_MAX) fail('E-RKE-LIMIT', 'too many words in this file', { line, col });
    out.push({ kind, s, line, col, len: s.length });
  };
  while (i < src.length) {
    const c = src[i];
    if (c === '\n') { i++; line++; lineStart = i; continue; }
    if (isSpace(c)) { i++; continue; }
    const col = i - lineStart + 1;
    const at = { line, col };
    if (c === '"' || c === "'") {
      const q = c; i++;
      let s = '', cps = 0;
      for (;;) {
        const d = src[i];
        if (d === undefined || d === '\n') fail('E-RKE-QUOTE', 'this quote is not closed on its line', at);
        if (d === q) { i++; break; }
        let cp;
        if (d === '\\') {
          const e = src[i + 1];
          if (e === '\\' || e === '"' || e === "'") { cp = e.codePointAt(0); i += 2; }
          else if (e === 'n') { cp = 10; i += 2; }
          else if (e === 't') { cp = 9; i += 2; }
          else if (e === 'u' && src[i + 2] === '{') {
            let h = i + 3, n = 0; cp = 0;
            while (n < 7 && /[0-9a-fA-F]/.test(src[h] || '')) { cp = cp * 16 + parseInt(src[h], 16); h++; n++; }
            if (!n || src[h] !== '}') fail('E-RKE-ESCAPE', 'write \\u{hex}', at);
            i = h + 1;
          } else fail('E-RKE-ESCAPE', 'unknown escape', at, "\\\\ \\\" \\' \\n \\t \\u{hex}");
          if (cp === 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) fail('E-RKE-ESCAPE', 'not a character', at);
        } else { cp = src.codePointAt(i); i += cp > 0xFFFF ? 2 : 1; }
        s += String.fromCodePoint(cp);
        if (++cps > WORD_MAX) fail('E-RKE-LIMIT', 'this quoted word is too long', at);
      }
      push(QUOTED, s, col);
      continue;
    }
    const st = i;
    while (i < src.length && !isSpace(src[i])) i++;
    let w = src.slice(st, i);
    if (w === 'rem') { while (i < src.length && src[i] !== '\n') i++; continue; }
    let tail = 0;
    const last = w[w.length - 1];
    if (last === '.' || last === ',') { tail = last === '.' ? DOT : COMMA; w = w.slice(0, -1); }
    if (w.length) {
      if (/^[.,]+$/.test(w)) fail('E-RKE-QUOTE', 'a dot or comma used as a key or a value must be quoted', at, 'write "." or ","');
      if (w.length > WORD_MAX) fail('E-RKE-LIMIT', 'this word is too long', at);
      push(WORD, w, col);
    }
    if (tail) push(tail, '', col + w.length);
  }
  return out;
}

const isIdent = (t) => t && t.kind === WORD && t.s.length > 0 && t.s.length < 32 && /^[A-Za-z_][A-Za-z0-9_]*$/.test(t.s);
function isNum(t) {
  if (!t || t.kind !== WORD || !t.s.length) return null;
  const m = /^(-?)(?:0[xX]([0-9a-fA-F]+)|([0-9]+))$/.exec(t.s);
  if (!m) return null;
  const v = m[2] !== undefined ? parseInt(m[2], 16) : parseInt(m[3], 10);
  if (v > 0x7FFFFFFF * 16) return null;
  return m[1] ? -v : v;
}
const is = (t, w) => t && t.kind === WORD && t.s === w;
const cps = (s) => Array.from(s);

// ── statements (rke_parse.c Statement) → a small model ───────────────────────
const VERBS = ['text', 'symbol', 'key', 'mod', 'layer', 'oneshot', 'sticky', 'momentary', 'toggle', 'switch',
  'pointer', 'mouse', 'macro', 'cancel', 'reset', 'wait', 'with', 'endwith'];
const isVerb = (t) => t && t.kind === WORD && VERBS.includes(t.s);
const META = ['name', 'abbrev', 'license', 'author', 'version', 'description'];
const DICT_ONE = ['dictionary', 'candidates', 'convertkey', 'onunmatched', 'chinese', 'connection', 'tones'];
const DICT_ALL = DICT_ONE.concat(['japanese', 'scheme']);
const STATES = ['cho', 'jung', 'jong', 'empty', 'syllables', 'repeat', 'prev', 'count', 'hangul', 'caps', 'shift',
  'layer', 'mode', 'before', 'after', 'true', 'false'];
const OPS = ['and', 'or', 'not', 'eq', 'ne', 'lt', 'le', 'gt', 'ge'];

// an action as the v3 action string lowlay_chord.c renders (RenderAction): the C engine reads that string
function quote3(s) {
  let o = '"';
  for (const ch of s) {
    if (ch === '\n') o += '\\n';
    else if (ch === '\t') o += '\\t';
    else if (ch.codePointAt(0) < 0x20) o += '\\u{' + ch.codePointAt(0).toString(16) + '}';
    else o += (ch === '"' || ch === '\\' ? '\\' : '') + ch;
  }
  return o + '"';
}
function argText(t) {
  const n = isNum(t);
  if (n !== null) return String(n);
  if (isIdent(t)) return t.s;
  return { str: t.s };   // a string item
}
function vector(v, wheel) {
  let dx = 0, dy = 0;
  if (v.length === 2 && isNum(v[0]) !== null && isNum(v[1]) !== null) return [isNum(v[0]), isNum(v[1])];
  if (!v.length || v.length % 2) return null;
  for (let i = 0; i < v.length; i += 2) {
    const m = isNum(v[i + 1]);
    if (m === null || m < 0) return null;
    if (is(v[i], 'up')) dy += wheel ? m : -m;
    else if (is(v[i], 'down')) dy += wheel ? -m : m;
    else if (is(v[i], 'left')) dx -= m;
    else if (is(v[i], 'right')) dx += m;
    else return null;
  }
  return [dx, dy];
}
// rke words of one action → { rhs } (v3 string, with `bare` marking a verbless letter) or null
function actionWords(v, isHold) {
  if (!v.length) return null;
  const verb = v[0], n = v.length;
  if (n === 1 && !isVerb(verb)) return { bare: true, str: verb.s };
  if (!isVerb(verb)) return null;
  const w = verb.s;
  const paren = (head, args) => head + '(' + args.join(',') + ')';
  const itemStr = (a) => (typeof a === 'object' ? a.str : a);
  if (w === 'text' || w === 'symbol') return n === 2 ? { verb: w, str: v[1].s } : null;
  if (w === 'cancel') return n === 1 ? { rhs: 'cancel actions' } : null;
  if (w === 'endwith') return n === 1 ? { rhs: 'endwith' } : null;
  if (w === 'macro') return n === 2 && isIdent(v[1]) ? { rhs: 'macro ' + v[1].s } : null;
  if (w === 'mod' || w === 'layer') return n === 2 && isIdent(v[1]) ? { rhs: (isHold ? 'momentary ' : 'oneshot ') + w + '(' + v[1].s + ')' } : null;
  if (w === 'wait') { const ms = isNum(v[1]); return n === 2 && ms !== null ? { rhs: 'wait ' + ms } : null; }
  if (w === 'key') {
    if (n < 2) return null;
    const a = argText(v[1]);
    let rhs = 'key ' + (typeof a === 'object' ? quote3(a.str) : a);
    if (n > 2) {
      const mods = [];
      for (let i = 2; i < n; i++) { if (!isIdent(v[i])) return null; mods.push(v[i].s); }
      rhs += ' ' + paren('mods', mods);
    }
    return { rhs };
  }
  if (w === 'with') {
    if (n < 2) return null;
    const mods = [];
    for (let i = 1; i < n; i++) { if (!isIdent(v[i])) return null; mods.push(v[i].s); }
    return { rhs: 'with ' + paren('mods', mods) };
  }
  if (w === 'oneshot' || w === 'sticky') {
    let at = 1, kind = 'mod';
    if (n === 3 && (is(v[1], 'mod') || is(v[1], 'layer'))) { kind = v[1].s; at = 2; }
    if (at + 1 !== n || !isIdent(v[at])) return null;
    return { rhs: 'oneshot ' + paren(kind, [v[at].s]) };
  }
  if (w === 'reset') {
    const at = n === 3 && is(v[1], 'layer') ? 2 : 1;
    if (n > 3 || (n > 1 && (at + 1 !== n || !isIdent(v[at])))) return null;
    return { rhs: 'reset ' + paren('layer', [n > 1 ? v[at].s : 'base']) };
  }
  if (w === 'momentary' || w === 'toggle' || w === 'switch') {
    const at = n === 3 && is(v[1], 'layer') ? 2 : 1;
    if (at + 1 !== n || !isIdent(v[at])) return null;
    return { rhs: w + ' ' + paren('layer', [v[at].s]) };
  }
  if (w === 'pointer') {
    if (n < 2) return null;
    let end = n;
    for (let i = 2; i < n; i++) if (is(v[i], 'profile')) { end = i; break; }
    const sub = v[1];
    if (!isIdent(sub)) return null;
    let head = sub.s === 'dragtoggle' ? 'drag-toggle' : sub.s, args;
    if (is(sub, 'move') || is(sub, 'wheel')) {
      const d = vector(v.slice(2, end), is(sub, 'wheel'));
      if (!d) return null;
      args = [String(d[0]), String(d[1])];
    } else {
      args = [];
      for (let i = 2; i < end; i++) { const a = argText(v[i]); args.push(itemStr(a)); }
    }
    let rhs = 'pointer ' + paren(head, args);
    if (end < n) {
      if (end + 2 !== n || !isIdent(v[end + 1])) return null;
      rhs += ' ' + paren('profile', [v[end + 1].s]);
    }
    return { rhs };
  }
  if (w === 'mouse') {
    let rhs = 'mouse';
    for (let i = 1; i < n; i++) { const a = argText(v[i]); rhs += ' ' + (typeof a === 'object' ? quote3(a.str) : a); }
    return { rhs };
  }
  return null;
}

function parseStatements(src) {
  if (src.length > SRC_MAX) fail('E-RKE-LIMIT', 'this file is too large');
  const toks = lex(src);
  const m = {
    meta: {}, engine: '', maps: [], combines: [], guards: [], guardOrder: [], moachigi: false,
    keys: [], keysSeen: false, chordterm: null, holdterm: null, holdpolicy: null,
    chords: [], macros: [], layerNames: [], dict: [], sawChord: false, holdpolicyTok: null,
  };
  let cur = [null], start = 0, count = 0;
  const layerIndex = (t) => {
    let i = m.layerNames.indexOf(t.s);
    if (i >= 0) return i;
    if (m.layerNames.length >= 15) return -2;
    m.layerNames.push(t.s);
    return m.layerNames.length - 1;
  };
  const statement = (s, first) => {
    const h = s[0];
    if (h.kind !== WORD) fail('E-RKE-HEAD', 'a statement starts with a word', h);
    const w = h.s;
    if (first !== (w === 'rke')) fail('E-RKE-HEAD', first ? 'a .rke file starts with: rke 1.' : 'rke comes once, first', h);
    if (w === 'rke') { if (s.length !== 2 || isNum(s[1]) !== 1) fail('E-RKE-FORMAT', 'this RubraKey reads rke 1', h); return; }
    if (META.includes(w)) {
      if (s.length < 2) fail('E-RKE-SHAPE', 'this needs a value', h);
      let v = '';
      for (let i = 1; i < s.length; i++) {
        if (s[i].kind === COMMA) { v += ','; continue; }
        if (i > 1) v += ' ';
        v += s[i].s;
      }
      if (v.length > WORD_MAX) fail('E-RKE-LIMIT', 'this value is too long', h);
      m.meta[w] = { v, tok: h };
      return;
    }
    if (w === 'engine' || w === 'holdpolicy') {
      if (s.length !== 2 || !isIdent(s[1])) fail('E-RKE-SHAPE', 'this takes one word', h);
      if (w === 'engine') { m.engine = s[1].s; m.engineTok = h; }
      else { m.holdpolicy = s[1].s; m.holdpolicyTok = h; }
      return;
    }
    if (DICT_ONE.includes(w)) {
      if (s.length !== 2 || s[1].kind === COMMA) fail('E-RKE-SHAPE', 'this takes one word', h);
      m.dict.push({ w, v: s[1].s, tok: h });
      return;
    }
    if (w === 'japanese') { if (s.length !== 1) fail('E-RKE-SHAPE', 'japanese takes nothing', h); m.dict.push({ w, tok: h }); return; }
    if (w === 'scheme') {
      let st = 1;
      for (let i = 1; i <= s.length; i++) {
        if (i < s.length && s[i].kind !== COMMA) continue;
        if (i - st !== 2 || s[st].kind === COMMA || s[st + 1].kind === COMMA)
          fail('E-RKE-SHAPE', 'write: scheme <name> <table.jdb>, <name> <table.jdb>.', s[st < s.length ? st : s.length - 1]);
        m.dict.push({ w, v: s[st].s, v2: s[st + 1].s, tok: s[st] });
        st = i + 1;
      }
      return;
    }
    if (w === 'chordterm' || w === 'holdterm') {
      const n = isNum(s[1]);
      if (s.length !== 2 || n === null) fail('E-RKE-SHAPE', 'this takes a number of milliseconds', h);
      m[w] = { v: n, tok: h };
      return;
    }
    if (w === 'moachigi') { if (s.length !== 1) fail('E-RKE-SHAPE', 'moachigi takes nothing', h); m.moachigi = true; m.moachigiTok = h; return; }
    if (w === 'guard') {
      if (s.length < 3 || !isIdent(s[1])) fail('E-RKE-SHAPE', 'write: guard <name> <expression>.', h);
      const ex = [];
      for (let i = 2; i < s.length; i++) {
        const n = isNum(s[i]);
        if (n !== null) ex.push({ num: n, tok: s[i] });
        else if (isIdent(s[i])) ex.push({ name: s[i].s, tok: s[i] });
        else fail('E-RKE-GUARD', 'a guard is made of names and numbers', s[i]);
      }
      m.guards.push({ name: s[1].s, ex, tok: h });
      return;
    }
    if (w === 'keys') {
      m.keysSeen = true; m.sawChord = true;
      const ks = [];
      for (let i = 1; i < s.length; i++) {
        if (s[i].kind === COMMA) continue;
        ks.push(s[i].kind === QUOTED ? s[i].s : s[i].s.replace(/_/g, ' '));
      }
      m.keys.push({ ks, tok: h });
      return;
    }
    if (['jamo', 'cho', 'mid', 'jong', 'char'].includes(w)) {
      const map = { kind: w, when: null, pairs: [], tok: h };
      let i = 1;
      if (i < s.length && is(s[i], 'when')) {
        i++;
        const st = i, ex = [];
        while (i < s.length && s[i].kind !== COMMA) {
          const n = isNum(s[i]);
          if (n !== null) ex.push({ num: n, tok: s[i] });
          else if (isIdent(s[i])) ex.push({ name: s[i].s, tok: s[i] });
          else fail('E-RKE-GUARD', 'a guard is made of names and numbers', s[i]);
          i++;
        }
        if (i === st) fail('E-RKE-GUARD', "'when' needs a guard", h);
        map.when = ex;
      }
      let pend = null;
      for (; i < s.length; i++) {
        const t = s[i];
        if (t.kind === COMMA) { if (pend) fail('E-RKE-PAIR', 'this key has no value', pend); continue; }
        if (!pend) { pend = t; continue; }
        const k = cps(pend.s), v = cps(t.s);
        if (k.length !== v.length) fail('E-RKE-ZIP', 'the key word and the value word must have the same number of characters', pend, 'one key gives one character: jamo rs ㄱㄴ.');
        for (let j = 0; j < k.length; j++) map.pairs.push({ k: k[j], v: v[j], tok: pend });
        pend = null;
      }
      if (pend) fail('E-RKE-PAIR', 'this key has no value', pend);
      m.maps.push(map);
      return;
    }
    if (w === 'combine') {
      if (s.length < 3 || !isIdent(s[1])) fail('E-RKE-SHAPE', 'write: combine jong ㄱㅅㄳ.', h);
      for (let i = 2; i < s.length; i++) {
        const t = s[i];
        if (t.kind === COMMA) continue;
        const c = cps(t.s);
        if (c.length !== 3) fail('E-RKE-COMBINE', 'each word is three jamo: first, second, result', t, 'combine jong ㄱㅅㄳ.');
        m.combines.push({ kind: s[1].s, a: c[0], b: c[1], r: c[2], tok: t });
      }
      return;
    }
    if (w === 'layer') {
      if (s.length < 2) fail('E-RKE-SHAPE', 'write: layer <name> [<name> ...].', h);
      cur = [];
      for (let i = 1; i < s.length; i++) {
        const t = s[i];
        if (t.kind === COMMA) continue;
        if (!isIdent(t)) fail('E-RKE-SHAPE', 'a layer name is a word', t);
        const idx = is(t, 'base') ? -1 : layerIndex(t);
        if (idx === -2 || cur.length >= 16) fail('E-RKE-LIMIT', 'too many layers', t);
        cur.push(idx === -1 ? null : m.layerNames[idx]);
      }
      return;
    }
    if (w === 'chord' || w === 'hold') {
      m.sawChord = true;
      let st = 1;
      for (let i = 1; i <= s.length; i++) {
        if (i < s.length && s[i].kind !== COMMA) continue;
        if (i - st < 2) fail('E-RKE-SHAPE', 'write: chord <keys> <action>', s[st < s.length ? st : s.length - 1]);
        const kt = s[st];
        const keys = kt.kind === QUOTED ? kt.s : kt.s.replace(/_/g, ' ');
        for (const layer of cur) {
          if (m.chords.length >= 2048) fail('E-RKE-LIMIT', 'too many chords', kt);
          const a = actionWords(s.slice(st + 1, i), w === 'hold');
          if (!a) fail('E-RKE-ACTION', 'this action cannot be read', s[st + 1], 'text, symbol, key, mod, layer, oneshot, momentary, toggle, switch, reset, pointer, mouse, macro, cancel');
          m.chords.push({ keys, layer, isHold: w === 'hold', a, tok: kt });
        }
        st = i + 1;
      }
      return;
    }
    if (w === 'macro') {
      if (s.length < 2 || !isIdent(s[1]) || (s.length > 2 && s[2].kind !== COMMA)) fail('E-RKE-SHAPE', 'write: macro <name>, <step>, <step>.', h);
      const steps = [];
      let st = 3;
      for (let i = 3; i <= s.length; i++) {
        if (i < s.length && s[i].kind !== COMMA) continue;
        const a = i === st ? null : actionWords(s.slice(st, i), false);
        if (!a) fail('E-RKE-ACTION', 'this macro step cannot be read', s[st < s.length ? st : s.length - 1], 'text, key, pointer, wait, with <mods>, endwith');
        steps.push({ a, tok: s[st] });
        st = i + 1;
      }
      m.macros.push({ name: s[1].s, steps, tok: h });
      return;
    }
    fail('E-RKE-HEAD', 'unknown word at the start of a statement', h,
      'rke name abbrev license author version description engine jamo cho mid jong char combine guard moachigi keys chordterm holdterm holdpolicy chord hold layer macro dictionary candidates convertkey onunmatched chinese japanese connection tones scheme');
  };
  for (let i = 0; i < toks.length; i++) {
    if (toks[i].kind !== DOT) continue;
    const s = toks.slice(start, i);
    if (!s.length) fail('E-RKE-SHAPE', 'an empty statement', toks[i]);
    statement(s, count === 0);
    count++;
    start = i + 1;
  }
  if (start < toks.length) fail('E-RKE-DOT', 'the last statement is not closed with a dot', toks[start]);
  if (!count) fail('E-RKE-HEAD', 'a .rke file starts with: rke 1.', { line: 1, col: 1 });
  // a verbless letter feeds the engine (symbol) when there is one, else it is text
  const engineFeeds = m.engine === 'hangul' || m.engine === 'dict';
  const fix = (a) => { if (a.bare) { a.verb = engineFeeds ? 'symbol' : 'text'; delete a.bare; } };
  m.chords.forEach((c) => fix(c.a));
  m.macros.forEach((mc) => mc.steps.forEach((s) => fix(s.a)));
  return m;
}

// ── guards (lowlay_expr.c): parse, check names, compile to the engine's postfix code ──
function parseGuard(ex, tokFor) {
  let at = 0, depth = 0;
  const peek = () => ex[at];
  const isW = (w) => peek() && peek().name === w;
  const err = (msg, help) => fail('E-LOW-EXPR', msg, (peek() && peek().tok) || tokFor, help);
  const atom = () => {
    const t = peek();
    if (t && t.num !== undefined) { at++; return { k: 'num', v: t.num }; }
    if (t && t.name !== undefined && !OPS.includes(t.name)) {
      at++;
      if (t.name === 'true') return { k: 'num', v: 1 };
      if (t.name === 'false') return { k: 'num', v: 0 };
      const e = { k: 'name', name: t.name, arg: '', tok: t.tok };
      const a = peek();
      if (a && a.name !== undefined && !OPS.includes(a.name)) { e.arg = a.name; at++; }
      return e;
    }
    return err("expected a value, a name or '('", 'operators are words: not and or eq ne lt le gt ge');
  };
  const unary = () => {
    if (isW('not')) {
      at++;
      if (depth + 1 > 8) err('expression is nested too deep (8)');
      depth++; const inner = unary(); depth--;
      return { k: 'not', l: inner };
    }
    return atom();
  };
  const CMPS = ['eq', 'ne', 'lt', 'le', 'gt', 'ge'];
  const cmp = () => {
    const l = unary();
    const t = peek();
    if (t && CMPS.includes(t.name)) {
      at++;
      const r = unary();
      if (peek() && CMPS.includes(peek().name)) err('comparisons cannot be chained', 'write (a lt b) and (b lt c)');
      return { k: 'cmp', c: CMPS.indexOf(t.name), l, r };
    }
    return l;
  };
  const and = () => { let l = cmp(); while (isW('and')) { at++; l = { k: 'and', l, r: cmp() }; } return l; };
  const or = () => { let l = and(); while (isW('or')) { at++; l = { k: 'or', l, r: and() }; } return l; };
  if (ex.length > 64) fail('E-LOW-EXPR', 'guard is too long (64 tokens)', tokFor);
  const e = or();
  if (at < ex.length) fail('E-LOW-EXPR', 'unexpected token in the guard', ex[at].tok, "a guard runs from 'when' to 'be' or 'do'");
  return e;
}
function checkNames(e, guardNames) {
  if (!e) return;
  if (e.k === 'name') {
    if (!STATES.includes(e.name) && !guardNames.includes(e.name))
      fail('E-LOW-EXPR-NAME', "unknown state name '" + e.name + "'", e.tok, 'a misspelled name is an error, never a silent false');
    return;
  }
  checkNames(e.l, guardNames); checkNames(e.r, guardNames);
}
const STATE_ID = { cho: 0, jung: 1, jong: 2, empty: 3 };
function compileGuard(e, guards) {
  const out = [];
  const emit = (b) => { if (out.length >= 24) throw new Error('cap'); out.push(b); };
  const comp = (e, depth, wantIdx) => {
    switch (e.k) {
      case 'num': if (e.v < 0 || e.v > 255) throw new Error('num'); emit(3); emit(e.v); return;
      case 'name': {
        if (e.arg) throw new Error('arg');
        if (STATE_ID[e.name] !== undefined) { emit(wantIdx ? 2 : 1); emit(STATE_ID[e.name]); return; }
        const sub = guards[e.name];
        if (!sub || depth >= 4) throw new Error('name');
        comp(sub, depth + 1, wantIdx); return;
      }
      case 'not': comp(e.l, depth, false); emit(0x10); return;
      case 'and': case 'or': comp(e.l, depth, false); comp(e.r, depth, false); emit(e.k === 'and' ? 0x11 : 0x12); return;
      case 'cmp': comp(e.l, depth, true); comp(e.r, depth, true); emit(0x20 + e.c); return;
    }
  };
  try { comp(e, 0, false); } catch (x) { return null; }
  return out.length ? out : null;
}
function runGuard(code, cho, jung, jong) {
  const st = [];
  for (let i = 0; i < code.length;) {
    const op = code[i++];
    if (op === 1 || op === 2 || op === 3) {
      if (i >= code.length || st.length >= 8) return 0;
      const a = code[i++];
      let v = 0;
      if (op === 3) v = a;
      else {
        const have = a === 0 ? cho >= 0 : a === 1 ? jung >= 0 : a === 2 ? jong > 0 : (cho < 0 && jung < 0 && jong <= 0);
        v = op === 1 ? (have ? 1 : 0) : a === 0 ? cho : a === 1 ? jung : a === 2 ? jong : (have ? 1 : 0);
      }
      st.push(v);
      continue;
    }
    if (op === 0x10) { if (st.length < 1) return 0; st.push(st.pop() ? 0 : 1); continue; }
    if (st.length < 2) return 0;
    const b = st.pop(), a = st.pop();
    let r;
    switch (op) {
      case 0x11: r = a && b ? 1 : 0; break;
      case 0x12: r = a || b ? 1 : 0; break;
      case 0x20: r = a === b ? 1 : 0; break;
      case 0x21: r = a !== b ? 1 : 0; break;
      case 0x22: r = a < b ? 1 : 0; break;
      case 0x23: r = a <= b ? 1 : 0; break;
      case 0x24: r = a > b ? 1 : 0; break;
      case 0x25: r = a >= b ? 1 : 0; break;
      default: return 0;
    }
    st.push(r);
  }
  return st.length === 1 ? st[0] : 0;
}

// ── chord actions (chord_parse.c ParseActionV3) ──────────────────────────────
const MOD = { lshift: 1, shift: 1, rshift: 2, ctrl: 4, control: 4, lctrl: 4, rctrl: 8, alt: 16, lalt: 16, ralt: 32, altgr: 32,
  gui: 64, win: 64, lgui: 64, lwin: 64, rgui: 128, rwin: 128 };
const modBit = (n) => MOD[n.toLowerCase()] || 0;
const VK = { BACK: 8, TAB: 9, RETURN: 13, SPACE: 32 };
const KEYNAMES = {
  left: [0x25, 1], right: [0x27, 1], up: [0x26, 1], down: [0x28, 1], home: [0x24, 1], end: [0x23, 1], pgup: [0x21, 1], pgdn: [0x22, 1],
  ins: [0x2D, 1], insert: [0x2D, 1], del: [0x2E, 1], delete: [0x2E, 1], apps: [0x5D, 1], menu: [0x5D, 1], prtsc: [0x2C, 1], printscreen: [0x2C, 1],
  numlock: [0x90, 0], num: [0x90, 0], scrolllock: [0x91, 0], scroll: [0x91, 0], scrlk: [0x91, 0], capslock: [0x14, 0], caps: [0x14, 0],
  volup: [0xAF, 1], volumeup: [0xAF, 1], voldown: [0xAE, 1], volumedown: [0xAE, 1], volmute: [0xAD, 1], mute: [0xAD, 1],
  mnext: [0xB0, 1], medianext: [0xB0, 1], mprev: [0xB1, 1], mediaprev: [0xB1, 1], mstop: [0xB2, 1], mediastop: [0xB2, 1],
  mplay: [0xB3, 1], playpause: [0xB3, 1], browserback: [0xA6, 1], browserfwd: [0xA7, 1], browserforward: [0xA7, 1],
  browserrefresh: [0xA8, 1], browserhome: [0xAC, 1], mail: [0xB4, 1], mediasel: [0xB5, 1], calc: [0xB7, 1], sleep: [0x5F, 0],
  back: [8, 0], backspace: [8, 0], enter: [13, 0], return: [13, 0], tab: [9, 0], space: [32, 0], esc: [27, 0], escape: [27, 0], pause: [0x13, 0],
  lshift: [0xA0, 0], rshift: [0xA1, 0], lctrl: [0xA2, 0], rctrl: [0xA3, 1], lalt: [0xA4, 0], ralt: [0xA5, 1],
  lwin: [0x5B, 1], lgui: [0x5B, 1], rwin: [0x5C, 1], rgui: [0x5C, 1],
};
function keyVK(name) {
  const n = name.toLowerCase();
  if (KEYNAMES[n]) return KEYNAMES[n][0];
  if (n.startsWith('kp')) {
    const k = n.slice(2);
    if (/^[0-9]$/.test(k)) return 0x60 + +k;
    const kp = { add: 0x6B, plus: 0x6B, sub: 0x6D, minus: 0x6D, mul: 0x6A, star: 0x6A, div: 0x6F, slash: 0x6F, dot: 0x6E, dec: 0x6E, enter: 13 };
    if (kp[k]) return kp[k];
  }
  if (n[0] === 'f' && n.length > 1 && /^[0-9]+$/.test(n.slice(1)) && n.length <= 3) {
    const f = +n.slice(1);
    if (f >= 1 && f <= 24) return 0x70 + f - 1;
  }
  if (name.length === 1) {
    const c = name;
    if (c >= 'a' && c <= 'z') return c.toUpperCase().charCodeAt(0);
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c.charCodeAt(0);
  }
  return 0;
}
const VKNAME = {};
for (const [n, [vk]] of Object.entries(KEYNAMES)) if (!VKNAME[vk]) VKNAME[vk] = n;

function tokens3(s) {   // ActTokens: at most 6 words of at most 31 characters
  const t = [];
  for (const w of s.split(/[ \t]+/)) {
    if (!w) continue;
    if (w[0] === '#') break;
    if (t.length >= 6) return null;
    if (w.length > 31) return null;
    t.push(w);
  }
  return t;
}
function parenArg(tok, name) {
  if (!tok.startsWith(name + '(') || tok.length < name.length + 3 || tok[tok.length - 1] !== ')') return null;
  const a = tok.slice(name.length + 1, -1);
  return a.length < 32 ? a : null;
}
const strictInt = (t, lo, hi) => (/^[+-]?[0-9]+$/.test(t.trim() === t ? t : 'x') && +t >= lo && +t <= hi ? +t : null);

// → { act, ... } or a string error kind ('bad' | 'macro' | 'symbol')
function parseAction(cl, a, isHold, forInput) {
  if (a.verb === 'text') return { act: 'text', text: a.str };
  if (a.verb === 'symbol') return forInput ? { act: 'symbol', text: a.str } : 'symbol';
  const t = tokens3(a.rhs);
  if (!t || !t.length) return 'bad';
  const v = t[0].toLowerCase(), n = t.length;
  let arg;
  if (v === 'key') {
    if (n < 2 || n > 3) return 'bad';
    const vk = keyVK(t[1]);
    if (!vk) return 'bad';
    let mod = 0;
    if (n === 3) {
      if ((arg = parenArg(t[2], 'mods')) === null) return 'bad';
      for (const mn of arg.split(',')) { const b = modBit(mn); if (!b) return 'bad'; mod |= b; }
    }
    return { act: 'key', vk, mod };
  }
  if (v === 'oneshot' || v === 'momentary') {
    const mom = v === 'momentary';
    if (n !== 2 || (mom && !isHold)) return 'bad';
    const holdOneshot = !mom && isHold;
    if ((arg = parenArg(t[1], 'mod')) !== null) { const b = modBit(arg); return b ? { act: 'modOneshot', mod: b, holdOneshot } : 'bad'; }
    if ((arg = parenArg(t[1], 'layer')) !== null) { const l = cl.layerId(arg); return l >= 0 ? { act: 'layerOneshot', target: l, holdOneshot } : 'bad'; }
    return 'bad';
  }
  if (v === 'reset') {
    if (n !== 2 || (arg = parenArg(t[1], 'layer')) === null || isHold) return 'bad';
    const l = cl.layerId(arg);
    return l >= 0 ? { act: 'reset', target: l } : 'bad';
  }
  if (v === 'toggle' || v === 'switch') {
    if (n !== 2 || (arg = parenArg(t[1], 'layer')) === null) return 'bad';
    const l = cl.layerId(arg);
    return l >= 0 ? { act: v, target: l } : 'bad';
  }
  if (v === 'pointer') {
    if (n < 2 || n > 3) return 'bad';
    let prof = -1;
    if (n === 3) {
      if ((arg = parenArg(t[2], 'profile')) === null) return 'bad';
      prof = ['slow', 'normal', 'fast', 'scroll'].indexOf(arg.toLowerCase());
      if (prof < 0) return 'bad';
    }
    const mv = parenArg(t[1], 'move'), wh = parenArg(t[1], 'wheel');
    if (mv !== null || wh !== null) {
      const p = (mv !== null ? mv : wh).split(',');
      if (p.length < 2) return 'bad';
      const dx = strictInt(p[0], -10000, 10000), dy = strictInt(p.slice(1).join(','), -10000, 10000);
      if (dx === null || dy === null) return 'bad';
      return { act: mv !== null ? 'ptrMove' : 'ptrWheel', p1: dx, p2: dy, prof: prof >= 0 ? prof : (mv !== null ? 1 : 3) };
    }
    const acts = { click: 0, down: 1, up: 2, 'drag-toggle': 3 };
    for (const [nm, ac] of Object.entries(acts)) {
      if ((arg = parenArg(t[1], nm)) === null) continue;
      const btn = ['left', 'right', 'middle'].indexOf(arg.toLowerCase());
      if (btn < 0) return 'bad';
      return { act: 'ptrBtn', p1: btn, p2: ac };
    }
    return 'bad';
  }
  if (v === 'macro') {
    if (n !== 2) return 'bad';
    const i = cl.macros.findIndex((m) => m.name === t[1]);
    return i >= 0 ? { act: 'macro', p1: i } : 'macro';
  }
  if (v === 'cancel') return n === 2 && t[1].toLowerCase() === 'actions' ? { act: 'cancel' } : 'bad';
  if (v === 'mouse') {
    if (n < 2) return 'bad';
    const s = t[1].toLowerCase();
    if (s === 'move') {
      if (n !== 4) return 'bad';
      const dx = strictInt(t[2], -10000, 10000), dy = strictInt(t[3], -10000, 10000);
      return dx === null || dy === null ? 'bad' : { act: 'mouseMove', p1: dx, p2: dy };
    }
    if (s === 'click' || s === 'down' || s === 'up') {
      if (n > 3) return 'bad';
      const b = n === 3 ? t[2].toLowerCase() : 'left';
      const btn = ['left', 'right', 'middle'].indexOf(b);
      return btn < 0 ? 'bad' : { act: 'mouseBtn', p1: btn, p2: s === 'down' ? 1 : s === 'up' ? 2 : 0 };
    }
    if (s === 'wheel') {
      if (n !== 3) return 'bad';
      const w = t[2].toLowerCase();
      const p1 = w === 'up' ? 120 : w === 'down' ? -120 : strictInt(t[2], -12000, 12000);
      return p1 === null ? 'bad' : { act: 'mouseWheel', p1 };
    }
    return 'bad';
  }
  return 'bad';
}
function parseMacroStep(cl, a, depth) {
  if (a.verb === 'text') return { kind: 'text', text: a.str };
  if (a.verb === 'symbol') return null;
  const t = tokens3(a.rhs);
  if (!t || !t.length) return null;
  const v = t[0].toLowerCase();
  if (v === 'wait') { const ms = t.length === 2 ? strictInt(t[1], 1, 2000) : null; return ms === null ? 'wait' : { kind: 'wait', ms }; }
  if (v === 'with') {
    let arg;
    if (t.length !== 2 || (arg = parenArg(t[1], 'mods')) === null || depth.d !== 0) return null;
    let mod = 0;
    for (const mn of arg.split(',')) { const b = modBit(mn); if (!b) return null; mod |= b; }
    depth.d++;
    return { kind: 'with', mod };
  }
  if (v === 'endwith') { if (t.length !== 1 || depth.d !== 1) return null; depth.d--; return { kind: 'endwith' }; }
  const r = parseAction(cl, a, false, false);
  if (typeof r === 'string') return null;
  if (r.act === 'key') return { kind: 'key', vk: r.vk, mod: r.mod };
  if (r.act === 'ptrMove' || r.act === 'ptrBtn' || r.act === 'ptrWheel') return { kind: 'ptr', r };
  return null;
}

// ── semantic check and build ─────────────────────────────────────────────────
function valueIndex(ch, type) {
  const tab = type === T_CHO ? CHO : type === T_JUNG ? JUNG : JONG;
  const i = tab.indexOf(ch[0], type === T_JONG ? 1 : 0);
  return i;
}
const validIdx = (t, i) => (t === T_CHO ? i >= 0 && i <= 18 : t === T_JUNG ? i >= 0 && i <= 20 : i >= 1 && i <= 27);
const err = (code, msg, tok, help) => fail(code, msg, tok, help);

function build(m) {
  const meta = m.meta;
  // lowlay_check.c — header values and names
  for (const [k, cap] of [['author', 128], ['license', 160], ['version', 32], ['description', 160]])
    if (meta[k] && meta[k].v.length >= cap) err('E-LOW-SHAPE', 'this layout field is too long', meta[k].tok);
  if (meta.abbrev && (!meta.abbrev.v.length || meta.abbrev.v.length > 4))
    err('E-LOW-SHAPE', 'layout abbrev takes 1 to 4 characters (2x2 icon: language above, layout below)', meta.abbrev.tok);
  if (m.engine && !['hangul', 'rules', 'dict', 'none'].includes(m.engine)) err('E-LOW-KIND', 'engine is one of: hangul rules dict none', m.engineTok);
  if (m.holdpolicy !== null && m.holdpolicy !== 'interrupt' && m.holdpolicy !== 'timeout') err('E-LOW-KIND', 'holdpolicy is interrupt or timeout', m.holdpolicyTok);
  for (const k of m.keys) if (!k.ks.length) err('E-LOW-SHAPE', 'keys takes the key strings of this layout', k.tok);
  for (const c of m.combines) if (!['cho', 'mid', 'jong'].includes(c.kind)) err('E-LOW-KIND', 'combine is cho, mid or jong', c.tok);
  const guardNames = [];
  for (const g of m.guards) {
    if (guardNames.includes(g.name)) err('E-LOW-DUP', "'" + g.name + "' is declared twice (or there are too many)", g.tok);
    guardNames.push(g.name);
  }
  const guardTrees = {};
  for (const g of m.guards) { const e = parseGuard(g.ex, g.tok); checkNames(e, guardNames); guardTrees[g.name] = e; }
  const whenTrees = new Map();
  for (const mp of m.maps) if (mp.when) { const e = parseGuard(mp.when, mp.tok); checkNames(e, guardNames); whenTrees.set(mp, e); }

  const name = meta.name ? meta.name.v.slice(0, 63) : '';
  const L = { name, abbrev: meta.abbrev ? meta.abbrev.v : '', meta: {}, engine: m.engine };
  for (const k of META) if (meta[k]) L.meta[k] = meta[k].v;

  const isChord = m.sawChord;
  const engine = m.engine;
  let cl = null;
  if (isChord) cl = buildChord(m, engine === 'hangul' || engine === 'dict');
  // engine fit (lowlay_build.c)
  const dict = engine === 'dict';
  const heads = [];
  for (const d of m.dict) heads.push({ h: d.w, tok: d.tok });
  for (const mp of m.maps) heads.push({ h: 'map', kind: mp.kind, tok: mp.tok });
  for (const c of m.combines) heads.push({ h: 'combine', tok: c.tok });
  for (const g of m.guards) heads.push({ h: 'guard', tok: g.tok });
  if (m.moachigi) heads.push({ h: 'moachigi', tok: m.moachigiTok });
  heads.sort((a, b) => a.tok.line - b.tok.line || a.tok.col - b.tok.col);
  for (const x of heads) {
    if (!dict && DICT_ALL.includes(x.h)) err('E-JMT-V4-MIX', 'dictionary settings belong to a dictionary layout', x.tok, 'write: engine dict.');
    if (dict && ['map', 'combine', 'guard', 'moachigi'].includes(x.h))
      err('E-JMT-V4-MIX', 'a dictionary layout has no key table or jamo rules', x.tok, 'the table lives in the dictionary; chords in front give letters to it');
    if (engine === 'none' || engine === 'static') {
      const jamoRule = x.h === 'combine' || x.h === 'guard' || x.h === 'moachigi' || (x.h === 'map' && x.kind !== 'char');
      if (jamoRule) err('E-JMT-V4-MIX', 'jamo and their rules need the hangul automaton', x.tok, 'write: engine hangul.');
      else if (isChord && x.h === 'map')
        err('E-JMT-V4-MIX', 'a chord layout has no character table: its chords give the text', x.tok, 'write the characters as chords, or make a separate static layout');
    }
  }
  if (dict) { L.kind = 'dict'; L.chord = cl; return L; }
  if (isChord && engine !== 'hangul') { L.kind = 'chord'; L.chord = cl; return L; }
  if (engine === 'none' || engine === 'static') { L.kind = 'static'; L.charMap = buildStatic(m); return L; }
  L.kind = 'hangul';
  L.hangul = buildHangul(m, guardTrees, whenTrees);
  if (cl) attachChordFront(L.hangul, cl);
  L.chord = cl;
  return L;
}

function buildStatic(m) {
  const map = {};
  for (const mp of m.maps) {
    if (mp.kind !== 'char') continue;
    if (mp.when) err('E-JMT-V4-GUARD', 'a static layout takes no guards', mp.tok);
    for (const p of mp.pairs) {
      const k = p.k.codePointAt(0);
      if (p.k.length !== 1 || p.v.length !== 1) err('E-JMT-V4-KEY', 'a static entry maps one character to one character', p.tok);
      if (k > 255) err('E-JMT-LATIN1', 'key must be a Latin-1 character', p.tok);
      map[p.k] = p.v;
    }
  }
  return map;
}

function buildHangul(m, guardTrees, whenTrees) {
  const hl = { keymap: new Array(128).fill(null), chars: new Array(128).fill(''), guarded: [], combines: [], moachigi: m.moachigi, dubeol: false };
  let sawJamo = false, sawSlot = false;
  for (const mp of m.maps) {
    let code = null;
    if (mp.when) {
      code = compileGuard(whenTrees.get(mp), guardTrees);
      if (!code) err('E-JMT-V4-GUARD', 'this guard cannot be compiled for the engine', mp.tok, 'the engine reads cho, jung, jong, empty and guards made of them');
    }
    const ty = mp.kind === 'cho' ? T_CHO : mp.kind === 'mid' ? T_JUNG : mp.kind === 'jong' ? T_JONG : NONE;
    const jamoKind = mp.kind === 'jamo';
    if (ty !== NONE) sawSlot = true;
    if (jamoKind) sawJamo = true;
    if (ty === NONE && !jamoKind) {   // char: a plain character outside the automaton
      if (code) err('E-JMT-V4-GUARD', 'a char line takes no guard', mp.tok);
      for (const p of mp.pairs) {
        if (p.k.length !== 1 || p.v.length !== 1) err('E-JMT-V4-KEY', 'a char entry maps one character to one character', p.tok);
        const k = p.k.charCodeAt(0);
        if (k < 33 || k > 126) err('E-JMT-ASCII', 'key must be an ASCII character', p.tok);
        hl.chars[k] = p.v;
      }
      continue;
    }
    for (const p of mp.pairs) {
      if (p.k.length !== 1) err('E-JMT-V4-KEY', 'this build maps one-character keys only', p.tok);
      const k = p.k.charCodeAt(0);
      if (k > 127) err('E-JMT-ASCII', 'key must be an ASCII character', p.tok);
      const kt = jamoKind ? (CONSONANTS.includes(p.v[0]) ? T_CHO : T_JUNG) : ty;
      const idx = valueIndex(p.v, kt);
      if (idx < 0 || !validIdx(kt, idx)) err('E-JMT-V4-VALUE', 'this is not a jamo of that kind', p.tok, 'write the jamo letter itself, e.g. cho "ㄱ"');
      if (code) {
        if (hl.guarded.length >= 128) err('E-JMT-RANGE', 'too many guarded keys', p.tok);
        hl.guarded.push({ key: k, code, t: kt, i: idx });
        if (!hl.keymap[k]) hl.keymap[k] = { t: kt, i: idx };
        continue;
      }
      hl.keymap[k] = { t: kt, i: idx };
    }
  }
  for (const c of m.combines) {
    const ty = c.kind === 'cho' ? T_CHO : c.kind === 'mid' ? T_JUNG : T_JONG;
    const a = valueIndex(c.a, ty), b = valueIndex(c.b, ty), r = valueIndex(c.r, ty);
    if (a < 0 || b < 0 || r < 0 || !validIdx(ty, a) || !validIdx(ty, b) || !validIdx(ty, r))
      err('E-JMT-V4-VALUE', 'combine takes three jamo of the same kind', c.tok);
    if (hl.combines.length >= 256) err('E-JMT-RANGE', 'too many combine rules', c.tok);
    hl.combines.push({ t: ty, a, b, r });
  }
  for (let k = 0; k < 128; k++) {
    if (!hl.chars[k]) continue;
    if (hl.keymap[k]) err('E-JMT-V4-KEY', "key '" + String.fromCharCode(k) + "' gives a jamo and a char", null, 'a key is either a jamo key or a char key');
    if (hl.moachigi) err('E-JMT-V4-MIX', 'a moachigi layout takes no char keys', null);
  }
  if (sawJamo && sawSlot)
    err('E-JMT-V4-MIX', 'a layout is either two-set (map jamo) or three-set (map cho/mid/jong)', null, 'two-set layouts do not say the slot - the automaton decides it');
  hl.dubeol = sawJamo;
  return hl;
}

function attachChordFront(hl, cl) {
  if (hl.moachigi) err('E-JMT-V4-MIX', 'a moachigi layout cannot also take chords', null, 'moachigi already reads keys pressed together - drop one of the two');
  let slots = hl.keymap.some((k) => k && k.t === T_JONG) || hl.guarded.some((g) => g.t === T_JONG);
  let jamoSym = false;
  for (const e of cl.chords) {
    if (e.act !== 'symbol') continue;
    for (const ch of e.text) {
      if (CHO.includes(ch) || JUNG.includes(ch)) { jamoSym = true; continue; }
      const c = ch.charCodeAt(0);
      if (c > 0 && c < 128 && hl.keymap[c]) continue;
      err('E-JMT-SYMBOL', "symbol '" + ch + "' is neither a jamo letter nor a key this layout maps", null, 'write the jamo itself (symbol "ㄱ"), or a key from a map line');
    }
  }
  if (jamoSym && slots) err('E-JMT-V4-MIX', 'jamo symbols are two-set jamo, but this layout maps final consonants', null, 'a chord front feeds the two-set automaton - write map jamo, not map cho/mid/jong');
  if (jamoSym) hl.dubeol = true;
}

function buildChord(m, forInput) {
  const cl = { keyBit: {}, comboTerm: 50, holdTerm: 200, timeout: false, layers: ['base'], chords: [], macros: [] };
  cl.layerId = (name) => {
    let i = cl.layers.indexOf(name);
    if (i < 0 && cl.layers.length < 16) { cl.layers.push(name); i = cl.layers.length - 1; }
    return i;
  };
  let bit = 0;
  // keys, then timing (the C reads them in file order; keys and timing do not depend on each other)
  for (const k of m.keys)
    for (const s of k.ks)
      for (const ch of s) {
        const c = ch.codePointAt(0);
        if (c > 127) err('E-JMT-ASCII', 'a chord key must be an ASCII character', k.tok);
        if (bit > 31) err('E-JMT-RANGE', 'a chord layout holds at most 32 keys', k.tok);
        cl.keyBit[ch] = bit++;
      }
  if (m.chordterm) { const v = m.chordterm.v; if (v < 1 || v > 1000) err('E-JMT-RANGE', 'chordterm must be 1..1000 ms', m.chordterm.tok); cl.comboTerm = v; }
  if (m.holdterm) { const v = m.holdterm.v; if (v < 1 || v > 5000) err('E-JMT-RANGE', 'holdterm must be 1..5000 ms', m.holdterm.tok); cl.holdTerm = v; }
  if (m.holdpolicy === 'timeout') cl.timeout = true;
  // the C adds layers by name as it first meets them: the rke parser's `layer` statements come first
  for (const n of m.layerNames) cl.layerId(n);
  for (const mc of m.macros) {
    if (cl.macros.length >= 8) err('E-JMT-RANGE', 'too many macros', mc.tok);
    const steps = [], depth = { d: 0 };
    for (const st of mc.steps) {
      if (cl.macros.reduce((n, x) => n + x.steps.length, 0) + steps.length >= 128) err('E-JMT-RANGE', 'too many macro steps', st.tok);
      if (st.a.verb === 'text' && st.a.str.length >= 256) err('E-JMT-ACTION', 'this macro step is not one the engine knows', st.tok);
      const r = parseMacroStep(cl, st.a, depth);
      if (!r || r === 'wait') err('E-JMT-ACTION', 'this macro step is not one the engine knows', st.tok, 'text, key, pointer, wait, with (mods ...), endwith');
      steps.push(r);
    }
    if (depth.d !== 0) err('E-JMT-ACTION', "a 'with' in this macro is never closed by 'endwith'", mc.tok);
    cl.macros.push({ name: mc.name, steps });
  }
  for (const c of m.chords) {
    let mask = 0;
    for (const ch of c.keys) {
      if (cl.keyBit[ch] === undefined) err('E-JMT-CHORD-KEY', 'this key is not one of the layout\'s chord keys', c.tok, 'declare them first: keys arts eyio.');
      mask |= (1 << cl.keyBit[ch]) >>> 0;
    }
    mask >>>= 0;
    const layer = c.layer === null ? 0 : cl.layerId(c.layer);
    if (layer < 0) err('E-JMT-RANGE', 'too many layers (or the layer has no name)', c.tok);
    if ((c.a.verb === 'text' || c.a.verb === 'symbol') && c.a.str.length >= 256)
      err('E-JMT-TEXT-LONG', "a chord's text is longer than 255 characters", c.tok, 'split it into a macro: macro name, text "...", text "...".');
    const r = parseAction(cl, c.a, c.isHold, forInput);
    if (r === 'symbol') err('E-JMT-SYMBOL', 'symbol feeds an engine, and this layout has none', c.tok, 'write engine hangul . to feed the hangul automaton, or use text');
    if (typeof r === 'string') err('E-JMT-ACTION', 'this action is not one the engine knows', c.tok, 'text, key, mod, layer, oneshot, momentary, toggle, switch, reset, pointer, mouse, macro, cancel');
    r.mask = mask; r.layer = layer; r.isHold = c.isHold; r.keys = c.keys;
    if (r.target === undefined) r.target = -1;
    cl.chords.push(r);
  }
  if (!cl.chords.length) err('E-JMT-SHAPE', 'a chord layout needs at least one chord', null);
  // ChordLayout_Finish: layer order (stable), the engine looks up within a layer
  cl.chords.sort((a, b) => a.layer - b.layer);
  delete cl.layerId;
  return cl;
}

// Rke_Is: a .rke file starts with `rke` (after blank lines and rem lines)
function isRke(src) {
  let p = 0;
  for (;;) {
    while (p < src.length && isSpace(src[p])) p++;
    if (src.startsWith('rem', p) && (p + 3 >= src.length || isSpace(src[p + 3]))) { while (p < src.length && src[p] !== '\n') p++; continue; }
    return src.startsWith('rke', p) && (isSpace(src[p + 3] || '') || src[p + 3] === '.');
  }
}

function parse(src) {
  try {
    if (!isRke(src)) fail('E-RKE-OLD', 'this is not a .rke layout (a .rke file starts with: rke 1.)', { line: 1, col: 1 }, 'an old .jmt layout is converted once with: rubrakey --convert <file.jmt>');
    const m = parseStatements(src);
    return { ok: true, layout: build(m) };
  } catch (e) {
    if (e instanceof RkeError) return { ok: false, error: { code: e.code, message: e.message, line: e.line, col: e.col, help: e.help } };
    throw e;
  }
}

// ── the Hangul automaton (fsm.c) ─────────────────────────────────────────────
class Fsm {
  constructor(hl) { this.hl = hl; this.init(); }
  init() { this.state = S_EMPTY; this.cho = -1; this.jung = -1; this.jong = -1; }
  combine(t, a, b) {
    for (const c of this.hl.combines) {
      if (c.t !== t) continue;
      if (c.a === a && c.b === b) return c.r;
      if (this.hl.moachigi && c.a === b && c.b === a) return c.r;
    }
    return -1;
  }
  map(ch) {
    const k = ch.charCodeAt(0);
    if (ch.length !== 1 || k >= 128) return null;
    const hl = this.hl;
    if (!hl.guarded.length) return hl.keymap[k];
    const empty = this.state === S_EMPTY;
    const cho = empty ? -1 : this.cho, jung = empty ? -1 : this.jung, jong = empty ? -1 : this.jong;
    for (const g of hl.guarded) if (g.key === k && runGuard(g.code, cho, jung, jong)) return { t: g.t, i: g.i };
    return hl.keymap[k];
  }
  key(ch) { return this.step(this.map(ch)); }
  symbol(ch) {
    if (ch.charCodeAt(0) < 128) return this.key(ch);
    let r = null;
    if (CHO.includes(ch)) r = { t: T_CHO, i: CHO.indexOf(ch) };
    if (JUNG.includes(ch)) r = { t: T_JUNG, i: JUNG.indexOf(ch) };
    return this.step(r);
  }
  peek() {
    if (this.state === S_CHO) return choJamo(this.cho);
    if (this.state === S_JUNG) return jungJamo(this.jung);
    if (this.state !== S_EMPTY) return compose(this.cho, this.jung, this.jong);
    return '';
  }
  flush() { const c = this.peek(); this.init(); return c; }
  backspace() {
    switch (this.state) {
      case S_EMPTY: return false;
      case S_CHO: case S_JUNG: this.init(); break;
      case S_CHO_JUNG: this.jung = -1; this.state = S_CHO; break;
      case S_CHO_JUNG_JONG: this.jong = -1; this.state = S_CHO_JUNG; break;
    }
    return true;
  }
  // → { commit, eaten }; the preedit is this.peek() afterwards
  step(r) {
    if (!r) return { commit: this.flush(), eaten: false };
    const direct = !this.hl.dubeol;
    let commit = '';
    const t = r.t, i = r.i;
    switch (this.state) {
      case S_EMPTY:
        if (t === T_CHO) { this.state = S_CHO; this.cho = i; }
        else if (t === T_JUNG) { this.state = S_JUNG; this.jung = i; }
        else commit = jongJamo(i);
        break;
      case S_CHO:
        if (t === T_CHO) {
          const x = this.combine(T_CHO, this.cho, i);
          if (x !== -1) this.cho = x;
          else { commit = choJamo(this.cho); this.cho = i; }
        } else if (t === T_JUNG) { this.state = S_CHO_JUNG; this.jung = i; }
        else { commit = choJamo(this.cho) + jongJamo(i); this.init(); }
        break;
      case S_JUNG:
        if (t === T_CHO) { commit = jungJamo(this.jung); this.init(); this.state = S_CHO; this.cho = i; }
        else if (t === T_JUNG) {
          const x = this.combine(T_JUNG, this.jung, i);
          if (x !== -1) this.jung = x;
          else { commit = jungJamo(this.jung); this.jung = i; }
        } else { commit = jungJamo(this.jung) + jongJamo(i); this.init(); }
        break;
      case S_CHO_JUNG:
        if (t === T_CHO) {
          const jong = !direct ? CHO_TO_JONG[i] : -1;
          if (jong !== -1) { this.state = S_CHO_JUNG_JONG; this.jong = jong; }
          else { commit = compose(this.cho, this.jung, -1); this.init(); this.state = S_CHO; this.cho = i; }
        } else if (t === T_JUNG) {
          const x = this.combine(T_JUNG, this.jung, i);
          if (x !== -1) this.jung = x;
          else { commit = compose(this.cho, this.jung, -1); this.init(); this.state = S_JUNG; this.jung = i; }
        } else { this.state = S_CHO_JUNG_JONG; this.jong = i; }
        break;
      case S_CHO_JUNG_JONG:
        if (t === T_CHO) {
          let x = -1;
          if (!direct) { const t2 = CHO_TO_JONG[i]; x = t2 > 0 ? this.combine(T_JONG, this.jong, t2) : -1; }
          if (x !== -1) this.jong = x;
          else { commit = compose(this.cho, this.jung, this.jong); this.init(); this.state = S_CHO; this.cho = i; }
        } else if (t === T_JUNG) {
          if (!direct) {
            const [j1, c2] = splitJong(this.jong);
            commit = compose(this.cho, this.jung, j1 > 0 ? j1 : -1);
            this.init(); this.state = S_CHO_JUNG; this.cho = c2; this.jung = i;
          } else { commit = compose(this.cho, this.jung, this.jong); this.init(); this.state = S_JUNG; this.jung = i; }
        } else {
          const x = this.combine(T_JONG, this.jong, i);
          if (x !== -1) this.jong = x;
          else { commit = compose(this.cho, this.jung, this.jong) + jongJamo(i); this.init(); }
        }
        break;
    }
    return { commit, eaten: true };
  }
}

// ── the chord engine (chord_layout.c ChordKb_*) ──────────────────────────────
const SUSTAINED = ['layerOneshot', 'modOneshot', 'ptrMove', 'ptrWheel'];
class ChordKb {
  constructor(cl, out) {
    this.cl = cl; this.out = out;   // out: { text(s), symbol(s), key(vk, mods) → bool handled, sendKey(vk, mods), mods(bits, down) }
    this.init(); this.curLayer = 0;
  }
  init() {
    this.curLayer = 0; this.momentary = -1; this.oneshotLayer = -1; this.oneshotMod = 0; this.heldMod = 0;
    this.pendMask = 0; this.pendKeys = 0; this.pendTick = 0; this.pendClosed = false; this.holdKeys = 0;
    this.role = new Map(); this.down = new Set(); this.ptr = new Map();   // key → [mx, my, wx, wy] (signs)
    this.drag = -1; this.macro = -1; this.macroStep = 0; this.macroMods = 0; this.macroT0 = 0; this.macroResume = 0;
  }
  eff() { return this.momentary >= 0 ? this.momentary : this.oneshotLayer >= 0 ? this.oneshotLayer : this.curLayer; }
  find(mask, layer, hold) { return this.cl.chords.find((e) => e.layer === layer && e.mask === mask && e.isHold === hold) || null; }
  covers(mask, layer) { return this.cl.chords.some((e) => e.layer === layer && ((e.mask & mask) >>> 0) === mask); }
  macroCancel() {
    if (this.macro < 0) return;
    if (this.macroMods) { this.out.mods(this.macroMods, false); this.macroMods = 0; }
    this.macro = -1; this.macroStep = 0;
  }
  macroRun(now) {
    while (this.macro >= 0) {
      const m = this.cl.macros[this.macro];
      if (now - this.macroT0 > 3000) { this.macroCancel(); return; }
      if (this.macroStep >= m.steps.length) { this.macroCancel(); return; }
      const st = m.steps[this.macroStep++];
      switch (st.kind) {
        case 'text': this.out.text(st.text); break;
        case 'key': this.out.sendKey(st.vk, st.mod); break;
        case 'with': if (st.mod) { this.macroMods |= st.mod; this.out.mods(st.mod, true); } break;
        case 'endwith': if (this.macroMods) { this.out.mods(this.macroMods, false); this.macroMods = 0; } break;
        case 'wait': this.macroResume = now + st.ms; return;
        default: break;   // the pointer is not drawn here
      }
    }
  }
  macroStart(i, now) {
    if (i < 0 || i >= this.cl.macros.length) return;
    this.macroCancel();
    this.macro = i; this.macroStep = 0; this.macroMods = 0; this.macroT0 = this.macroResume = now;
    this.macroRun(now);
  }
  ptrStop() { this.ptr.clear(); }
  ptrActive() {   // PtrRecalc: the sums of what the held keys ask for
    let mx = 0, my = 0, wx = 0, wy = 0;
    for (const v of this.ptr.values()) { mx += v[0]; my += v[1]; wx += v[2]; wy += v[3]; }
    return mx || my || wx || wy;
  }
  exec(e, now) {
    const clr = () => { this.oneshotMod = 0; this.oneshotLayer = -1; };
    switch (e.act) {
      case 'text': this.out.text(e.text); clr(); break;
      case 'key': {
        const mods = e.mod | this.oneshotMod;
        if (!this.out.key(e.vk, mods)) this.out.sendKey(e.vk, mods);
        clr(); break;
      }
      case 'mouseMove': case 'mouseBtn': case 'mouseWheel': case 'ptrBtn': clr(); this.out.pointer && this.out.pointer(e); break;
      case 'modOneshot': this.oneshotMod |= e.mod; break;
      case 'layerOneshot': this.oneshotLayer = e.target >= 0 ? e.target : -1; break;
      case 'toggle': this.curLayer = this.curLayer === e.target && e.target >= 0 ? 0 : (e.target >= 0 ? e.target : 0); this.oneshotLayer = -1; break;
      case 'switch': this.curLayer = e.target >= 0 ? e.target : 0; this.oneshotLayer = -1; break;
      case 'ptrMove': case 'ptrWheel': clr(); this.out.pointer && this.out.pointer(e); break;
      case 'cancel': this.ptrStop(); this.drag = -1; this.macroCancel(); clr(); break;
      case 'macro': this.macroStart(e.p1, now); clr(); break;
      case 'symbol': this.out.symbol(e.text); clr(); break;
      case 'reset': this.ptrStop(); this.drag = -1; this.macroCancel(); clr(); this.curLayer = e.target >= 0 ? e.target : 0; break;
    }
  }
  releaseAll() {
    if (this.heldMod) this.out.mods(this.heldMod, false);
    this.macroCancel();
    const keep = this.curLayer;
    this.init();
    this.curLayer = keep;
  }
  complete(now) {
    const layer = this.eff(), m = this.pendMask;
    const held = now - this.pendTick;
    const tap = this.find(m, layer, false), hold = this.find(m, layer, true);
    let use = null;
    if (hold && !SUSTAINED.includes(hold.act) && held >= this.cl.holdTerm) use = hold;
    else if (tap) use = tap;
    else if (hold && !SUSTAINED.includes(hold.act)) use = hold;
    if (use) this.exec(use, now);
    else this.oneshotLayer = -1;
    this.pendMask = 0; this.pendKeys = 0; this.pendClosed = false;
  }
  confirmHold(he) {
    if (he.act === 'ptrMove' || he.act === 'ptrWheel') {
      const sg = (x) => (x > 0 ? 1 : x < 0 ? -1 : 0);
      for (const [k, r] of this.role) {
        if (r !== 1) continue;
        const v = this.ptr.get(k) || [0, 0, 0, 0];
        if (he.act === 'ptrMove') { v[0] = sg(he.p1); v[1] = sg(he.p2); } else { v[2] = sg(he.p1); v[3] = sg(he.p2); }
        this.ptr.set(k, v);
        this.role.set(k, 2);
      }
      this.holdKeys = this.pendKeys;
      this.pendMask = 0; this.pendKeys = 0; this.pendClosed = false;
      this.out.pointer && this.out.pointer(he);
      return;
    }
    if (he.holdOneshot) {
      if (he.act === 'layerOneshot') { if (he.target >= 0) this.oneshotLayer = he.target; }
      else this.oneshotMod |= he.mod;
    } else if (he.act === 'layerOneshot') {
      if (he.target >= 0) this.momentary = he.target;
    } else {
      this.heldMod |= he.mod;
      this.out.mods(he.mod, true);
    }
    for (const [k, r] of this.role) if (r === 1) this.role.set(k, 2);
    this.holdKeys = this.pendKeys;
    this.pendMask = 0; this.pendKeys = 0; this.pendClosed = false;
  }
  // phys: the physical key (one per key cap); ch: the character it types now
  keyDown(phys, ch, now) {
    const bit = this.cl.keyBit[ch];
    if (ch.length !== 1 || ch.charCodeAt(0) >= 128 || bit === undefined) return false;
    if (this.down.has(phys)) {
      this.down.delete(phys);
      const r = this.role.get(phys);
      if (r === 1 && this.pendKeys > 0) this.pendKeys--;
      else if (r === 2 && this.holdKeys > 0) this.holdKeys--;
      this.role.delete(phys);
    }
    if (this.macro >= 0) this.macroCancel();
    if (this.pendClosed && this.pendMask) {
      for (const [k, r] of this.role) if (r === 1) this.role.set(k, 3);
      this.complete(now);
    }
    if (this.pendMask) {
      const he = this.find(this.pendMask, this.eff(), true);
      let confirm = he && SUSTAINED.includes(he.act);
      if (confirm) {
        const el = now - this.pendTick;
        if (el <= this.cl.comboTerm && this.covers((this.pendMask | (1 << bit)) >>> 0, this.eff())) confirm = false;
        else if (this.cl.timeout && el < this.cl.holdTerm) confirm = false;
      }
      if (confirm) this.confirmHold(he);
    }
    this.down.add(phys); this.role.set(phys, 1);
    if (this.pendKeys === 0) this.pendTick = now;
    this.pendKeys++;
    this.pendMask = (this.pendMask | (1 << bit)) >>> 0;
    return true;
  }
  keyUp(phys, now) {
    if (!this.down.has(phys)) return false;
    this.down.delete(phys);
    const r = this.role.get(phys); this.role.delete(phys);
    if (r === 3) return true;
    if (r === 2) {
      this.ptr.delete(phys);
      if (this.holdKeys > 0) this.holdKeys--;
      if (this.holdKeys <= 0) {
        if (this.heldMod) { this.out.mods(this.heldMod, false); this.heldMod = 0; }
        this.momentary = -1; this.holdKeys = 0;
      }
      return true;
    }
    this.pendClosed = true;
    if (this.pendKeys > 0) this.pendKeys--;
    if (this.pendKeys <= 0) this.complete(now);
    return true;
  }
  pendingHold() {
    if (!this.pendMask || this.pendClosed) return null;
    const he = this.find(this.pendMask, this.eff(), true);
    return he && SUSTAINED.includes(he.act) ? he : null;
  }
  // ChordKb_NextTickMs: in how many ms to call tick(), or 0
  nextTickMs(now) {
    if (this.macro >= 0) { const ms = this.macroResume - now; return ms <= 0 ? 1 : Math.min(ms, 2000); }
    if (this.ptrActive()) return 15;
    if (!this.pendingHold()) return 0;
    const ms = this.pendTick + Math.max(this.cl.holdTerm, this.cl.comboTerm) + 1 - now;
    return ms <= 0 ? 1 : Math.min(ms, 60000);
  }
  tick(now) {
    let moved = false;
    if (this.macro >= 0 && now - this.macroResume >= 0) { this.macroRun(now); moved = true; }
    const he = this.pendingHold();
    if (!he) return moved;
    const el = now - this.pendTick;
    if (el <= this.cl.comboTerm || el < this.cl.holdTerm) return moved;
    this.confirmHold(he);
    return true;
  }
}

// ── a typing session: the glue text_service.c puts between keys, the engines and the document ──
//   Keys are named by the character they type on a US keyboard ('a', 'A', ' ', '\b' backspace,
//   '\n' enter, '\t' tab); phys names the key cap (the unshifted character).
const SHIFTED = '~!@#$%^&*()_+{}|:"<>?', UNSHIFTED = '`1234567890-=[]\\;\',./';
function physOf(ch) {
  if (ch >= 'A' && ch <= 'Z') return ch.toLowerCase();
  const i = SHIFTED.indexOf(ch);
  return i >= 0 ? UNSHIFTED[i] : ch;
}
class Session {
  constructor(layout) {
    this.L = layout;
    this.doc = '';
    this.keyLog = [];      // keys that do not type (arrows, Ctrl+C …): [vk, mods]
    this.sent = [];        // every key the engine sends the application, for the page to show: [vk, mods]
    this.ptrLog = [];      // every pointer action, for the page to show
    this.physMods = 0;     // modifiers the engine holds down (momentary mod, macro `with`)
    this.fsm = layout.kind === 'hangul' ? new Fsm(layout.hangul) : null;
    const self = this;
    if (layout.chord && layout.kind !== 'dict') {
      this.kb = new ChordKb(layout.chord, {
        text(s) { self.flushFsm(); self.doc += s; },
        symbol(s) { for (const ch of s) self.fsmResult(self.fsm.symbol(ch)); },
        key(vk, mods) {   // HangulKeySink: only in front of the automaton
          if (!self.fsm || self.fsm.state === S_EMPTY) return false;
          if (vk === VK.BACK && !mods) { self.fsm.backspace(); return true; }
          self.flushFsm();
          return false;
        },
        sendKey(vk, mods) { self.appKey(vk, mods | self.physMods); },
        mods(bits, down) { self.physMods = down ? (self.physMods | bits) : (self.physMods & ~bits); },
        pointer(e) { self.lastPointer = e; self.ptrLog.push(e); },
      });
    }
  }
  get preedit() { return this.fsm ? this.fsm.peek() : ''; }
  get text() { return this.doc + this.preedit; }
  flushFsm() { if (this.fsm && this.fsm.state !== S_EMPTY) this.doc += this.fsm.flush(); }
  fsmResult(r) { if (r.commit) this.doc += r.commit; return r; }
  deleteBack() { if (this.doc) this.doc = Array.from(this.doc).slice(0, -1).join(''); }
  appKey(vk, mods) {   // a key the application receives
    this.sent.push([vk, mods]);
    if (mods & ~3) { this.keyLog.push([vk, mods]); return; }
    if (vk === VK.BACK && !mods) this.deleteBack();
    else if (vk === VK.RETURN && !mods) this.doc += '\n';
    else if (vk === VK.TAB && !mods) this.doc += '\t';
    else if (vk === VK.SPACE && !mods) this.doc += ' ';
    else if (vk >= 0x41 && vk <= 0x5A) this.doc += mods & 3 ? String.fromCharCode(vk) : String.fromCharCode(vk + 32);
    else if (vk >= 0x30 && vk <= 0x39 && !mods) this.doc += String.fromCharCode(vk);
    else this.keyLog.push([vk, mods]);
  }
  pass(ch) {   // the key goes on to the application as the US character
    if (this.physMods & ~3) { const vk = ch === '\b' ? 8 : ch === '\n' ? 13 : ch === '\t' ? 9 : physOf(ch).toUpperCase().charCodeAt(0); this.keyLog.push([vk, this.physMods]); return; }
    if (ch === '\b') this.deleteBack();
    else this.doc += ch;
  }
  keyDown(ch, now) {
    const L = this.L;
    if (this.kb && this.kb.keyDown(physOf(ch), ch, now || 0)) return true;
    if (L.kind === 'static') { this.pass(ch === '\b' || ch === '\n' || ch === '\t' ? ch : (L.charMap[ch] !== undefined ? L.charMap[ch] : ch)); return true; }
    if (L.kind === 'hangul') {
      if (ch === '\b') { if (!this.fsm.backspace()) this.pass(ch); return true; }
      const c = ch.charCodeAt(0);
      if (c < 128 && L.hangul.chars[c] && !(this.physMods & ~3)) { this.flushFsm(); this.doc += L.hangul.chars[c]; return true; }
      const r = this.fsmResult(this.fsm.key(ch));
      if (!r.eaten) this.pass(ch);
      return true;
    }
    this.pass(ch);
    return true;
  }
  keyUp(ch, now) { if (this.kb) this.kb.keyUp(physOf(ch), now || 0); }
  tick(now) { return this.kb ? this.kb.tick(now) : false; }
  nextTickMs(now) { return this.kb ? this.kb.nextTickMs(now) : 0; }
  // run the engine's clock up to `until` the way the IME's timer does
  advance(from, until) {
    let now = from;
    for (let guard = 0; guard < 5000 && now < until; guard++) {
      const ms = this.nextTickMs(now);
      if (ms <= 0) return until;
      now = Math.min(now + ms, until);
      this.tick(now);
    }
    return Math.max(now, until);
  }
  releaseAll() { if (this.kb) this.kb.releaseAll(); }
  // for the page: modifiers held down now, and those waiting for the next key (one-shot)
  modState() { return { held: this.physMods | (this.kb ? this.kb.heldMod : 0), pending: this.kb ? this.kb.oneshotMod : 0 }; }
  // for the page: the pointer and wheel directions the held keys ask for now [mx, my, wx, wy]
  ptrVector() {
    const v = [0, 0, 0, 0];
    if (this.kb) for (const x of this.kb.ptr.values()) for (let i = 0; i < 4; i++) v[i] += x[i];
    return v;
  }
  commit() { this.flushFsm(); }
  layerName() { return this.kb ? this.L.chord.layers[this.kb.eff()] : ''; }
}

// ── what a key does now (the on-screen keyboard) ────────────────────────────
function keyFace(L, ch) {
  if (L.kind === 'static') return L.charMap[ch] !== undefined ? L.charMap[ch] : ch;
  if (L.kind === 'hangul') {
    const r = L.hangul.keymap[ch.charCodeAt(0)];
    if (!r) return L.hangul.chars[ch.charCodeAt(0)] || '';
    return r.t === T_CHO ? choJamo(r.i) : r.t === T_JUNG ? jungJamo(r.i) : jongJamo(r.i);
  }
  return '';
}
function actionLabel(L, e) {
  const cl = L.chord;
  switch (e.act) {
    case 'text': case 'symbol': return e.text === ' ' ? '␣' : e.text === '\n' ? '⏎' : e.text;
    case 'key': return modLabel(e.mod) + (VKNAME[e.vk] || (e.vk >= 0x30 && e.vk <= 0x5A ? String.fromCharCode(e.vk).toLowerCase() : '#' + e.vk));
    case 'modOneshot': return modLabel(e.mod).replace(/\+$/, '');
    case 'layerOneshot': case 'toggle': case 'switch': return '→' + cl.layers[e.target];
    case 'reset': return '⟲' + (e.target > 0 ? cl.layers[e.target] : '');
    case 'macro': return '▶' + cl.macros[e.p1].name;
    case 'cancel': return '✕';
    case 'ptrMove': case 'mouseMove': return arrows(e.p1, e.p2, false);
    case 'ptrWheel': return '⇕' + arrows(e.p1, e.p2, true);
    case 'mouseWheel': return '⇕' + arrows(0, e.p1, true);
    case 'ptrBtn': case 'mouseBtn': return '◉' + ['L', 'R', 'M'][e.p1] + (e.act === 'ptrBtn' ? ['', '↓', '↑', '⇄'][e.p2] : ['', '↓', '↑'][e.p2] || '');
    default: return '◉';
  }
}
function arrows(dx, dy, wheel) {   // move: + is down; wheel: + is up
  const v = wheel ? (dy > 0 ? '↑' : dy < 0 ? '↓' : '') : (dy > 0 ? '↓' : dy < 0 ? '↑' : '');
  return v + (dx > 0 ? '→' : dx < 0 ? '←' : '');
}
function modLabel(m) {
  let s = '';
  if (m & 12) s += 'Ctrl+';
  if (m & 48) s += 'Alt+';
  if (m & 192) s += 'Win+';
  if (m & 3) s += 'Shift+';
  return s;
}

const api = { parse, Session, Fsm, keyFace, actionLabel, modLabel, physOf, VKNAME, compose, CHO, JUNG, JONG };
if (typeof module !== 'undefined' && module.exports) module.exports = api;
else root.RKE = api;
})(typeof window !== 'undefined' ? window : globalThis);
