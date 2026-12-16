# RubraKey file formats — reference

Everything RubraKey loads comes from files you can read and edit. This page is the complete
reference: the source formats, what each statement means, the build step, and every message the
tools can print. The README has the friendly introduction and worked examples.

## The four files

| File | What it is | Who writes it | Who reads it |
|---|---|---|---|
| `*.rke` | **layout source**: UTF-8 text you edit | you | the compiler (`rubrakey --build`) |
| `*.jdt` | **dictionary source**: UTF-8 text, one entry per line | you | the compiler (`rubrakey --build-dict`) |
| `*.rkk` | **built layout**: the binary the IME reads | the compiler | the IME |
| `*.jdb` | **built dictionary**: the binary the IME maps | the compiler | the IME |

The IME reads only the built files. Compiling checks the whole source, so a layout that appears in
the list is one that loaded cleanly, including its dictionary. Building happens for you:
installing (`rubrakey.exe --register`, run by the MSI) builds what ships and what is already in
the layout folders, and the manager app (`rubrakey.exe`) builds new or edited sources when it
starts and after Settings → Apply.

```sh
rubrakey --check      layout.rke        # check the source; says whether the build is current
rubrakey --build      layout.rke        # writes layout.v1.rkk beside it (the number is the built format)
rubrakey --build-dir  <folder>          # builds what is missing or older than its source
rubrakey --convert    old.jmt [-o new.rke]   # an old .jmt (any version) -> .rke; the old file is kept
rubrakey --build-dict words.jdt -o words.jdb
rubrakey --import-dict other.txt -o words.jdt [--limit N] [--name ..] [--license ..]
rubrakey --import-klc us-dvorak.klc -o dvorak.rke        # a Windows layout source -> a static .rke
rubrakey --import-ngs sebeol.key -o sebeol.rke            # a Nalgaeset layout file -> a .rke
rubrakey --expand     layout.rke -o flat.rke    # write the layout again as one plain .rke
rubrakey --export     @ko_3bul -o ko.rke        # write a built-in layout as a source file
```

Every command that writes a `.rke` reads it back and compares it with what it meant to write, and
keeps it only when the two are the same layout.

Where files are looked up, in order: beside the layout file, `%APPDATA%\RubraKey\layouts`
(dictionaries: `...\dicts`), `%PROGRAMDATA%\RubraKey\...`, then the install folder. A dictionary is
named by a plain file name ending in `.jdb`, with no folders in the name.

## Layout source (`.rke`)

A whole layout, the standard two-set Hangul layout:

```rke
rke 1.
name 두벌식 표준.
abbrev KO2S.
engine hangul.
jamo acdefgqrstvwxz ㅁㅊㅇㄷㄹㅎㅂㄱㄴㅅㅍㅈㅌㅋ.
jamo bhijklmnopuy ㅠㅗㅑㅓㅏㅣㅡㅜㅐㅔㅕㅛ.
jamo ABCDEFGHIJKLMNOP ㅁㅠㅊㅇㄸㄹㅎㅗㅑㅓㅏㅣㅡㅜㅒㅖ, QRSTUVWXYZ ㅃㄲㄴㅆㅕㅍㅉㅌㅛㅋ.
combine jong ㄱㅅㄳ ㄴㅈㄵ ㄴㅎㄶ ㄹㄱㄺ ㄹㅁㄻ ㄹㅂㄼ ㄹㅅㄽ ㄹㅌㄾ ㄹㅍㄿ ㄹㅎㅀ
             ㅂㅅㅄ.
combine mid ㅗㅏㅘ ㅗㅐㅙ ㅗㅣㅚ ㅜㅓㅝ ㅜㅔㅞ ㅜㅣㅟ ㅡㅣㅢ.
```

### Lexical rules

- Words are separated by **spaces** (spaces, tabs, line breaks).
- **`.`** closes a statement and **`,`** separates items inside one. They are punctuation only at
  the **end** of a word or standing alone: `a.` is `a` and then the end, while the dot and comma
  inside `',.py` are characters.
- **`rem`** starts a comment that runs to the end of the line. There is no other comment marker.
- **Quotes** `"…"` and `'…'` are the same. Use them only when a word holds a space, ends in a dot or
  comma, or starts with a quote. Escapes: `\\` `\"` `\'` `\n` `\t` `\u{hex}`.
- **`_`** is the space bar inside a chord key set (`keys qwer asdf _.`, `chord _ text " ".`).
  Anywhere else it is an underscore.
- Numbers are decimal (`200`) or `0x2A`.
- **An unknown word is an error.** A typo never changes a layout silently.

### Header

```rke
rke 1.                     rem the first statement: the format version
name Sebeolsik Final.      rem several words join with one space
abbrev KO3F.               rem tray icon, 1-4 characters: language on top, layout below
engine hangul.             rem hangul | none | dict
license "Public layout.".
```

`author`, `version` and `description` are written the same way.

### Keys to characters

```rke
cho kh ㄱㄴ.          rem a three-set layout fixes the place: cho (initial), mid (medial), jong (final)
jamo r ㄱ.            rem a two-set layout lets the automaton choose the place (a layout uses one way or the other)
char JKL 456.         rem a plain character, no Hangul (in a Hangul layout it ends the syllable first)
```

After the head come **pairs of a key word and a value word**. When the key word is one character,
the whole value word is that key's value; when it is several, it is paired character by character
with a value word of the same length (`E-RKE-ZIP` otherwise). Commas between pairs are only for
reading. Shifted keys are written as they are typed (`QWER`, `!`); there are no hidden defaults.
A dot or comma used as a key or a value is quoted: `char "." ㆍ.`

`combine` joins two jamo typed in a row. Each word is three jamo: first, second, result.

```rke
combine jong ㄱㅅㄳ ㄴㅈㄵ.
combine cho ㄱㄱㄲ.
moachigi.             rem press order does not matter within a syllable
```

### Conditional key values: `when`

A key can give a different jamo depending on the syllable being composed. Name a condition with
`guard`, then use it with `when` up to the first comma:

```rke
guard jongslot cho and jung and not jong.
jong when jongslot, frtcev ㄻㅀㄿㅋㄵㄳ.
```

A guard is made of the state names `cho` `jung` `jong` `empty`, other guards, numbers, `not`, `and`, `or` and
the comparisons `eq ne lt le gt ge`; `and` binds tighter than `or`. There are no parentheses:
split a grouped expression into two named guards.

### Chord layouts: keys pressed together

```rke
rke 1.
name ex_chord.
engine none.
keys qwer asdf _.               rem the keys chords use, declared first
chordterm 50.                   rem ms in which keys count as pressed together
holdterm 200.                   rem ms after which a held key counts as held
holdpolicy interrupt.           rem interrupt | timeout
chord qw b, qe c, a text " ".   rem a chord and what it does; one word with no verb is text
hold a momentary num.           rem what a held key does
layer num.                      rem the chords below belong to layer num
chord q 1, w 2.
layer base.                     rem back to the base layer
macro sign, text chorded, key enter.
chord qwer macro sign.
```

`layer a b c.` puts the chords after it into every named layer at once, until the next `layer`.

Actions:

| Action | What it does |
|---|---|
| `ㄱ`, `x`, `text "a b"` | types text; on a layout with an engine, a bare word goes to the engine (`symbol`) |
| `symbol ㄱ` | gives a jamo or a mapped key to the engine |
| `key NAME mods…` | sends a key, e.g. `key left`, `key s ctrl` |
| `mod ctrl` | a modifier while held |
| `oneshot shift`, `oneshot layer sym` | applies to the next chord only |
| `layer x` | on a chord: x for the next chord; on a hold: x while held |
| `momentary x`, `toggle x`, `switch x` | x while held, x on/off, x from now on |
| `reset`, `reset x` | drops every held, one-shot and toggled modifier and layer, then goes to x (default `base`) |
| `pointer move up 5 right 3` | moves the pointer (directions `up down left right`) |
| `pointer wheel up 1`, `pointer click left` | scrolls; clicks, `down`, `up`, `dragtoggle` a button |
| `pointer … profile fast` | the speed curve of a repeated move |
| `macro name`, `cancel` | runs a macro; cancels the chord in progress |

Macro steps are `text`, `key`, `pointer`, `wait ms`, `with mods…` and `endwith`.

A Hangul layout can put chords in front of its keys (the one-hand layout does): the bare words in
its chords go to the automaton.

### Dictionary layouts: `engine dict`

```rke
rke 1.
name Japanese (romaji).
abbrev JARO.
engine dict.
dictionary romaji-kana.jdb.        rem keys to letters
candidates japanese.jdb.           rem letters to candidates
convertkey space.                  rem space | tab | hanja | convert | f9
onunmatched flush.                 rem flush | cancel
japanese.                          rem or: chinese simplified.  chinese traditional.
connection japanese-conn.jdc.
tones chinese-simplified-tones.jdb.
scheme xiaohe chinese-simplified-xiaohe.jdb, ziranma chinese-simplified-ziranma.jdb.
```

The tables themselves live in dictionaries (`.jdt` below); the layout names them. A dictionary
layout can also have a chord front, written as above.

## Old layouts (`.jmt`)

RubraKey now reads only `.rke`. An old `.jmt` (any version: `FormatVersion = 1..3` or the
`layout format 4 .` grammar) is not loaded and gets `E-RKE-OLD`. Convert it once:

```sh
rubrakey --convert my-layout.jmt            # writes my-layout.rke beside it; the .jmt is kept
```

or in the manager app, **File ▸ Convert an old .jmt layout**. Nothing in your folders is converted
behind your back. The new file is kept only when it loads back as the same layout. Comments are
not carried over. The `E-JMT-*` messages below come from the checks the converter shares with the
`.rke` compiler, so some of them appear for `.rke` files too.

## Dictionary source (`.jdt`)

```text
JamotongData 1
Type = sequence
Name = romaji kana
Version = 1.0.0
License = CC0-1.0
Source = where these entries came from
# a comment
ka	か
kya	きゃ
```

`Type` is `sequence` (keys to letters) or `candidates` (a reading to several candidates — repeat
the same reading once per candidate, in the order you want them offered). The first line is fixed.
Each data row is the key, a **tab**, and what it produces; `\u{hex}` works on both sides, and a
candidate dictionary's reading may be any script. Building sorts the entries, rejects duplicates, and writes a binary the
IME maps read-only; opening it checks the header and the index, and a layout that uses it checks
the whole file (checksum, order, key characters) before the layout can be used.

A candidate row may carry a third field, its **cost** - a whole number 0..65535, smaller is more
common (`zhongguo` TAB `中国` TAB `310`). Give every row a cost or none (`E-DICT-ROW`). Costs should
add up meaningfully: RubraKey cuts a reading that is not one entry into the entries whose costs sum
lowest (plus a small amount per word), offers that **sentence** as the first candidate, then the
whole reading's own candidates, then the first word's and shorter prefixes'. Choosing a candidate
that covers only the front of the reading leaves the rest, and its candidates open next. A dictionary
with costs is written as format 3; without costs it stays format 1 or 2 and older RubraKey reads it.
`rubrakey --import-dict` keeps the cost of a five-column (Mozc-style) source.

## Limits

| Thing | Limit |
|---|---|
| a `.rke` file | 1,048,576 characters, 200,000 words |
| one word | 511 characters |
| chords per layout / layers / macros / macro steps | 2048 / 16 / 8 / 128 |
| one chord's text | 255 characters |
| dictionary: typed side / output / entries | 32 / 64 characters, 500,000 entries |
| layouts in the list | no limit (a settings file is read up to index 256) |

## Messages

Every diagnostic prints as `file:line:column: severity: message [CODE]` with a `help:` line when
there is something to suggest. Warnings do not stop a load; errors do.

| Code | Meaning | What to do |
|---|---|---|
| `E-RKE-OLD` | this is not a `.rke` layout | convert it: `rubrakey --convert old.jmt` |
| `E-RKE-HEAD` | a statement starts with an unknown word, or the file does not start with `rke 1.` | check the spelling; the first statement is `rke 1.` |
| `E-RKE-FORMAT` | this file is a newer `.rke` version | update RubraKey |
| `E-RKE-DOT` | the last statement is not closed with a dot | end every statement with `.` |
| `E-RKE-QUOTE` | a quote is not closed on its line, or a bare `.`/`,` is used as a key or value | write `"."` or `","` |
| `E-RKE-ESCAPE` | unknown escape or not a character | `\\ \" \' \n \t \u{hex}` |
| `E-RKE-SHAPE` | a statement has the wrong shape | the message shows the shape, e.g. `chord <keys> <action>` |
| `E-RKE-ZIP` | the key word and the value word have different lengths | one key gives one character: `jamo rs ㄱㄴ.` |
| `E-RKE-PAIR` | a key has no value | write the value after the key |
| `E-RKE-COMBINE` | a combine word is not three jamo | `combine jong ㄱㅅㄳ.` |
| `E-RKE-GUARD` | a guard holds something other than names and numbers | name a sub-condition with its own `guard` |
| `E-RKE-ACTION` | this action or macro step cannot be read | see the action table above |
| `E-RKE-LIMIT` | a word, the file, or the number of chords or layers is over its limit | see Limits |
| `E-RKE-MEMORY` | out of memory | - |
| `E-RKE-CONVERT` | the converted layout does not load back as the same layout; nothing was written | report it with the old file |
| `E-DICT-DUP` | this key is defined twice | keep one of the two rows |
| `E-DICT-EMPTY` | the source has no entries | write one 'keys TAB output' line per entry |
| `E-DICT-KEY` | the typed side takes printable ASCII without spaces | this is what is pressed on the keyboard |
| `E-DICT-HEAD` | Name (127), License (255) or Version (63) is longer than the dictionary can hold | name the licence here and keep its full text in a file beside the dictionary |
| `E-DICT-KIND` | unknown dictionary Type | Type = sequence |
| `E-DICT-LIMIT` | too many entries (max 500000) | - |
| `E-DICT-LINE` | a line is longer than 1023 bytes | one entry per line |
| `E-DICT-MAGIC` | this is not a RubraKey dictionary source | the first line must be 'JamotongData 1' |
| `E-DICT-MEMORY` | out of memory | - |
| `E-DICT-OPEN` | cannot open the dictionary source | - |
| `E-DICT-ROW` | a data row must be <keys> TAB <output> (a candidate row may add TAB <cost>, on every row or none) | e.g. 'ka' then a tab then the letters it types |
| `E-DICT-VALUE` | the output side cannot be used (bad escape, lone surrogate, NUL or too long) | write the letters directly or as \u{hex} |
| `E-DICT-VERSION` | this source uses a newer dictionary format | update RubraKey to build it |
| `E-DICT-WRITE` | cannot write the dictionary file | check that the folder exists and is writable |
| `E-JMB-KIND` | this layout kind cannot be built | - |
| `E-JMB-MEMORY` | out of memory | - |
| `E-JMB-WRITE` | cannot write the built layout | check that the folder exists and is writable |
| `E-JMT-ACTION` | unknown macro step | steps: text "...", key NAME [mods(...)], pointer ..., wait <ms>, with mods(...) / endwith |
| `E-JMT-ASCII` | Key: key must be an ASCII character | - |
| `E-JMT-BLOCK` | Begin inside another Begin block | close the first block with End |
| `E-JMT-BUILTIN` | this built-in layout cannot be extended | ko_2bul keeps its rules in the engine, so it cannot be written as a file |
| `E-JMT-COUNT` | Key: number of specs must equal number of keys | one spec per key, e.g. 'Key khj = C0 C2 C11' |
| `E-JMT-CYCLE` | Extends forms a loop | remove the loop between these files |
| `E-JMT-DEPTH` | Extends chain is deeper than 4 | flatten a level with 'rubrakey.exe --expand' |
| `E-JMT-DICT` | the dictionary must be a plain file name ending in .jdb | no folders in the name - the file lives beside the layout or in the dictionary folder |
| `E-JMT-DICT-BAD` | this layout has no usable dictionary | - |
| `E-JMT-DICT-KIND` | this dictionary is not a sequence dictionary | build it with 'Type = sequence' |
| `E-JMT-DICT-MISSING` | the dictionary named here was not found | put it beside the layout or in the dictionary folder |
| `E-JMT-DUBEOL` | Composition = dubeol: a key cannot type a final consonant (T) directly | use C keys - dubeol turns them into finals from context |
| `E-JMT-DUP-CHORD` | same chord defined twice in this file | remove one of the two lines (in format version 3 this is an error) |
| `E-JMT-ENCODING` | line is not valid UTF-8 (or contains U+FFFD) | save the file as UTF-8 |
| `E-JMT-ENGINE` | 'Type = input' needs an engine this RubraKey has | add 'Engine = sequence' |
| `E-JMT-EXTENDS-INCLUDE` | an included fragment cannot use Extends | put Extends in the main layout file |
| `E-JMT-EXTENDS-TWICE` | only one Extends line is allowed | use Include for extra fragments |
| `E-JMT-EXTENDS-TYPE` | the base layout is a different Type | extend a layout of the same kind |
| `E-JMT-FORMAT-NEWER` | the file uses a newer FormatVersion than this RubraKey reads | update RubraKey |
| `E-JMT-IDENTITY` | Map cannot be used with 'Identity = passthrough' in the same file | remove 'Identity = passthrough' to remap keys |
| `E-JMT-INCLUDE` | cannot include this file here | - |
| `E-JMT-KEY-SYNTAX` | Key: expected a bit number after '=' | e.g. 'Key j = 0' |
| `E-JMT-LEVEL` | a value is outside the level this directive allows | see the limits table |
| `E-JMT-LIMIT` | too many macros (max 8) | - |
| `E-JMT-LINE-LONG` | line is longer than 255 characters | split it into several lines (a key list can be written over several Key lines) |
| `E-JMT-MACRO` | no macro with this name | define it first with 'Macro <name> ... EndMacro' |
| `E-JMT-MAP-LEN` | Map: left and right sides must have the same length | write one output character for each key, e.g. 'Map qwe = abc' |
| `E-JMT-OPEN` | cannot open file | - |
| `E-JMT-BLOCK` | a Begin/End block is malformed (no directive, never closed, nested, or End on its own) | one block at a time, closed with 'End' |
| `E-JMT-PHYSKEY` | a physical key name (@Q, @SC10, @VK_OEM_1) is not valid | use a US position, a scan code or a virtual-key name |
| `E-JMT-RANGE` | Key: bit out of range (0..31) or non-ASCII key | bits 0..31; a key list takes consecutive bits from the start bit |
| `E-JMT-READ` | reading stopped here (read error or invalid UTF-8) | save the file as UTF-8; the lines after this point were not read |
| `E-JMT-REQUIRES` | this layout asks for a newer RubraKey | update RubraKey |
| `E-JMT-REQUIRES-MISSING` | a FormatVersion 3 layout must say which RubraKey it needs | add 'RequiresJamotong = 0.33.0' |
| `E-JMT-SEQ-INLINE` | a layout file cannot hold the table itself | put the entries in a dictionary source (.jdt), build it with 'rubrakey --build-dict' and write 'Dictionary = name.jdb' |
| `E-JMT-STRING` | bad string: unterminated, unknown escape, NUL, surrogate or too long | write text "..." with escapes \\" \\\\ \\n \\t \\u{hex} |
| `E-JMT-SYMBOL` | 'symbol' needs an engine, or names something the engine cannot take | v4: write `engine hangul .` and a jamo letter or a mapped key; v1-v3: a layout with 'Type = input' and an 'Engine =' line; a chord layout has no engine |
| `E-JMT-TEXT-LONG` | a chord's text is longer than 255 characters (23 in the old v2 grammar) | split it into a macro of several `text` steps |
| `E-JMT-TOO-LONG` | file has more than 20000 lines | - |
| `E-JMT-CHORD-KEY` | a chord uses a key the v4 chord layout never declared | declare them first: keys "arts" "eyio" . |
| `E-JMT-KIND` | a v4 value is not one of the kinds this directive takes | holdpolicy is interrupt or timeout |
| `E-JMT-SHAPE` | a v4 form has the wrong shape | write: chord "<keys>" be <action> . |
| `E-JMT-V4-MIX` | the layout mixes things that do not go together | two-set (`map jamo`) or three-set (`map cho/mid/jong`), not both; jamo symbols need a two-set layout; `moachigi` or chords, not both; `moachigi` takes no `char` |
| `E-JMT-TYPE` | Key: type must be C, M or T | C = choseong, M = jungseong, T = jongseong |
| `E-JMT-TYPE-UNKNOWN` | unknown Type | Type must be static, hangul, chord or (format 3) input |
| `E-JMT-UNDECLARED` | chord references a key not declared with 'Key' | declare every chord key first, e.g. 'Key j = 0' |
| `E-JMT-UNKNOWN-DIRECTIVE` | unknown directive for this layout kind | check the spelling against the directive list |
| `E-JMT-VALUE` | Identity must be passthrough or map | passthrough = keys go through unchanged (like the built-in QWERTY) |
| `W-JMT-ABBREV-LONG` | Abbrev is longer than 4 characters - the 2x2 icon shows only the first 4 | use 1 to 4 characters |
| `W-JMT-DUP-CHORD` | same chord defined twice in this file - the first definition is used | remove one of the two lines |
| `W-JMT-EMPTY-LAYER` | a layer has no chords | remove it or give it chords |
| `W-JMT-IGNORED-LINE` | unrecognised line ignored (format 1 only) | in format 2 and later this is an error |
| `W-JMT-UNKNOWN-KEY` | unknown header key - ignored | check the spelling; the message suggests the closest key |

## See also

- README: "Custom keyboard layouts" for the introduction and worked examples.
- `example.rke`, `example-dvorak.rke`, `example-chord.rke` ship with RubraKey as commented samples.
- The [typing playground](https://rubidus-api.github.io/rubrakey/playground/) reads a `.rke` in the browser, so you can try a layout before installing it.
