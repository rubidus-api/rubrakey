# 루브라키 파일 형식 — 참고서

루브라키가 읽는 것은 모두 사람이 읽고 고칠 수 있는 파일에서 온다. 이 문서는 전체 참고서다. 원본 형식,
문장마다의 뜻, 굽기, 도구가 낼 수 있는 모든 메시지를 싣는다. 쉬운 소개와 예제는 README 에 있다.

## 네 가지 파일

| 파일 | 무엇 | 누가 쓰나 | 누가 읽나 |
|---|---|---|---|
| `*.rke` | **자판 원본**: 사람이 고치는 UTF-8 글월 | 사용자 | 컴파일러 (`rubrakey --build`) |
| `*.jdt` | **사전 원본**: UTF-8 글월, 한 줄에 항목 하나 | 사용자 | 컴파일러 (`rubrakey --build-dict`) |
| `*.rkk` | **구운 자판**: 입력기가 읽는 이진 | 컴파일러 | 입력기 |
| `*.jdb` | **구운 사전**: 입력기가 매핑하는 이진 | 컴파일러 | 입력기 |

입력기는 구운 파일만 읽는다. 굽기가 원본 전체를 검사하므로, 목록에 뜬 자판은 사전까지 성하게 읽힌 자판이다.
굽기는 알아서 된다. 설치(MSI 가 부르는 `rubrakey.exe --register`)가 배포 자판과 자판 폴더에 이미 있는 것을 굽고,
관리 앱(`rubrakey.exe`)이 뜰 때와 설정 → 적용 뒤에 새것이나 고친 원본을 굽는다.

```sh
rubrakey --check      layout.rke        # 원본 검사. 구운 파일이 최신인지도 알려 준다
rubrakey --build      layout.rke        # 옆에 layout.v1.rkk 를 쓴다 (숫자는 구운 형식의 판)
rubrakey --build-dir  <폴더>            # 없거나 원본보다 오래된 것만 굽는다
rubrakey --convert    old.jmt [-o new.rke]   # 옛 .jmt(어느 판이든) → .rke. 옛 파일은 그대로 둔다
rubrakey --build-dict words.jdt -o words.jdb
rubrakey --import-dict other.txt -o words.jdt [--limit N] [--name ..] [--license ..]
rubrakey --import-klc us-dvorak.klc -o dvorak.rke        # 윈도 자판 원본 → 정적 .rke
rubrakey --import-ngs sebeol.key -o sebeol.rke            # 날개셋 자판 파일 → .rke
rubrakey --expand     layout.rke -o flat.rke    # 자판을 평범한 .rke 하나로 다시 쓴다
rubrakey --export     @ko_3bul -o ko.rke        # 내장 자판을 원본 파일로 쓴다
```

`.rke` 를 쓰는 명령은 모두 쓴 것을 다시 읽어 쓰려던 자판과 견주고, 같은 자판일 때만 남긴다.

파일을 찾는 차례: 자판 파일 옆, `%APPDATA%\RubraKey\layouts`(사전은 `...\dicts`), `%PROGRAMDATA%\RubraKey\...`,
설치 폴더. 사전은 `.jdb` 로 끝나는 맨 파일 이름으로 적는다. 이름에 폴더를 넣지 않는다.

## 자판 원본 (`.rke`)

자판 하나 전체 (두벌식 표준):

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

### 어휘

- 낱말은 **빈칸**(공백·탭·줄바꿈)으로 나뉜다.
- **`.`** 는 문장을 닫고 **`,`** 는 문장 안의 항목을 나눈다. 둘은 낱말 **끝**에 붙어 있거나 홀로 있을 때만
  구두점이다. `a.` 는 `a` 다음 마침이고, `',.py` 안의 점과 쉼표는 글자다.
- **`rem`** 부터 줄 끝까지는 주석이다. 다른 주석 기호는 없다.
- **따옴표** `"…"` 와 `'…'` 는 같다. 낱말에 빈칸이 들었거나, 점·쉼표로 끝나거나, 따옴표로 시작할 때만 쓴다.
  이스케이프: `\\` `\"` `\'` `\n` `\t` `\u{hex}`.
- **`_`** 는 조합 글쇠 묶음 안에서만 스페이스 바다(`keys qwer asdf _.`, `chord _ text " ".`). 다른 자리에서는 밑줄이다.
- 숫자는 십진(`200`)과 `0x2A`.
- **모르는 낱말은 오류다.** 오타가 자판을 조용히 바꾸지 않는다.

### 머리

```rke
rke 1.                     rem 첫 문장. 형식의 판
name 세벌식 최종.          rem 여러 낱말은 빈칸 하나로 이어 붙는다
abbrev KO3F.               rem 알림 영역 아이콘 1~4글자. 위는 언어, 아래는 자판
engine hangul.             rem hangul | none | dict
license "공개 배열.".
```

`author`, `version`, `description` 도 같은 꼴이다.

### 글쇠 → 글자

```rke
cho kh ㄱㄴ.          rem 세 벌은 자리를 못 박는다: cho(초성) mid(중성) jong(종성)
jamo r ㄱ.            rem 두 벌은 자리를 오토마타가 정한다 (한 자판은 둘 중 하나만 쓴다)
char JKL 456.         rem 한글이 아닌 그냥 글자 (한글 자판에서는 조합 중인 음절을 먼저 끝낸다)
```

머리 뒤는 **글쇠 낱말과 값 낱말의 짝**이다. 글쇠 낱말이 한 글자면 값 낱말 전체가 그 글쇠의 값이고, 여러
글자면 같은 길이의 값 낱말과 글자마다 짝짓는다(다르면 `E-RKE-ZIP`). 짝 사이의 쉼표는 읽기 좋으라고 둔다.
윗글쇠는 치는 그대로(`QWER`, `!`) 적는다. 숨은 기본값은 없다. 점이나 쉼표를 글쇠나 값으로 쓰면 따옴표로 싼다: `char "." ㆍ.`

`combine` 은 이어 친 두 낱자를 하나로 만든다. 낱말 하나가 낱자 셋(첫째, 둘째, 결과)이다.

```rke
combine jong ㄱㅅㄳ ㄴㅈㄵ.
combine cho ㄱㄱㄲ.
moachigi.             rem 한 음절 안에서는 누른 차례가 상관없다
```

### 조건이 붙은 글쇠 값: `when`

글쇠가 지금 조합 중인 음절에 따라 다른 낱자를 낼 수 있다. 조건에 `guard` 로 이름을 붙이고, `when` 부터 첫 쉼표까지에 쓴다:

```rke
guard jongslot cho and jung and not jong.
jong when jongslot, frtcev ㄻㅀㄿㅋㄵㄳ.
```

가드는 상태 이름 `cho` `jung` `jong` `empty`, 다른 가드, 숫자, `not` `and` `or`, 견줌 `eq ne lt le gt ge` 로
적는다. `and` 가 `or` 보다 먼저 묶인다. 괄호는 없다. 묶음이 필요하면 이름 붙은 가드 둘로 나눈다.

### 조합 자판: 함께 누르는 글쇠

```rke
rke 1.
name ex_chord.
engine none.
keys qwer asdf _.               rem 조합에 쓰는 글쇠. 먼저 선언한다
chordterm 50.                   rem 이 ms 안에 누른 글쇠는 함께 누른 것
holdterm 200.                   rem 이 ms 넘게 누르면 누르고 있는 것
holdpolicy interrupt.           rem interrupt | timeout
chord qw b, qe c, a text " ".   rem 조합과 그 동작. 동사 없는 낱말 하나는 글자다
hold a momentary num.           rem 누르고 있을 때의 동작
layer num.                      rem 아래 조합은 num 층의 것이다
chord q 1, w 2.
layer base.                     rem 기본 층으로 돌아간다
macro sign, text chorded, key enter.
chord qwer macro sign.
```

`layer a b c.` 는 다음 `layer` 문장까지의 조합을 이름 붙은 층 모두에 한꺼번에 넣는다.

동작:

| 동작 | 하는 일 |
|---|---|
| `ㄱ`, `x`, `text "a b"` | 글자를 친다. 엔진이 있는 자판에서 맨 낱말은 엔진으로 간다(`symbol`) |
| `symbol ㄱ` | 낱자나 매핑된 글쇠를 엔진에 넘긴다 |
| `key 이름 수식키…` | 글쇠를 보낸다. 예: `key left`, `key s ctrl` |
| `mod ctrl` | 누르는 동안 수식키 |
| `oneshot shift`, `oneshot layer sym` | 다음 조합 하나에만 |
| `layer x` | 조합 자리면 다음 조합 하나만 x, 누르기 자리면 누르는 동안 x |
| `momentary x`, `toggle x`, `switch x` | 누르는 동안 x, x 켜기/끄기, 이제부터 x |
| `reset`, `reset x` | 걸린 수식키·원샷·토글 층을 모두 풀고 x 로 간다(기본 `base`) |
| `pointer move up 5 right 3` | 포인터를 움직인다(방향 `up down left right`) |
| `pointer wheel up 1`, `pointer click left` | 굴린다. 단추를 누른다(`click` `down` `up` `dragtoggle`) |
| `pointer … profile fast` | 되풀이 이동의 빠르기 곡선 |
| `macro 이름`, `cancel` | 매크로를 돌린다. 치던 조합을 취소한다 |

매크로 단계는 `text`, `key`, `pointer`, `wait ms`, `with 수식키…`, `endwith` 다.

한글 자판도 글쇠 앞에 조합을 둘 수 있다(한 손 자판이 그렇다). 그 조합의 맨 낱말은 오토마타로 간다.

### 사전 자판: `engine dict`

```rke
rke 1.
name Japanese (romaji).
abbrev JARO.
engine dict.
dictionary romaji-kana.jdb.        rem 글쇠열 → 글자
candidates japanese.jdb.           rem 글자 → 후보
convertkey space.                  rem space | tab | hanja | convert | f9
onunmatched flush.                 rem flush | cancel
japanese.                          rem 또는: chinese simplified.  chinese traditional.
connection japanese-conn.jdc.
tones chinese-simplified-tones.jdb.
scheme xiaohe chinese-simplified-xiaohe.jdb, ziranma chinese-simplified-ziranma.jdb.
```

표 자체는 사전(아래 `.jdt`)에 두고, 자판은 그 이름만 적는다. 사전 자판도 위와 같이 조합을 앞에 둘 수 있다.

## 옛 자판 (`.jmt`)

루브라키는 이제 `.rke` 만 읽는다. 옛 `.jmt`(`FormatVersion = 1..3` 이든 `layout format 4 .` 문법이든)는
읽지 않고 `E-RKE-OLD` 를 낸다. 한 번 옮기면 된다:

```sh
rubrakey --convert my-layout.jmt            # 옆에 my-layout.rke 를 쓴다. .jmt 는 그대로 둔다
```

관리 앱에서는 **File ▸ Convert an old .jmt layout** 이다. 사용자 폴더의 파일을 몰래 옮기지 않는다. 새 파일은
다시 읽어 같은 자판일 때만 남는다. 주석은 옮기지 않는다. 아래 `E-JMT-*` 메시지는 변환기와 `.rke` 컴파일러가
함께 쓰는 검사에서 나오므로, `.rke` 에서도 일부가 나온다.

## 사전 원본 (`.jdt`)

```text
JamotongData 1
Type = sequence
Name = romaji kana
Version = 1.0.0
License = CC0-1.0
Source = 이 자료가 어디서 왔는지
# 주석
ka	か
kya	きゃ
```

`Type` 은 `sequence`(글쇠열 → 글자) 또는 `candidates`(읽기 → 후보 여럿 — 같은 읽기를 후보 수만큼
적고, 적은 차례가 보여 줄 차례다)다. 첫 줄은 고정이다. 자료 줄은 키, **탭**, 낼 글자이고,
`\u{16진}` 은 **양쪽 모두** 쓸 수 있다. 후보 사전의 읽기는 어느 문자든 된다. 구우면 항목을
정렬하고 중복을 거르며, 입력기가 읽기 전용으로 매핑하는 이진을 만든다. 열 때 머리부와 색인을
보고, 그 사전을 쓰는 자판을 읽을 때 파일 전체(검사합·차례·키 글자)를 본다.

후보 사전의 줄은 셋째 칸에 **비용**을 둘 수 있다 — 0..65535 의 정수, 작을수록 흔하다(`zhongguo` 탭 `中国` 탭
`310`). 모든 줄에 두거나 하나도 두지 않는다(`E-DICT-ROW`). 비용은 **더해서 견줄 수 있어야** 한다: 루브라키는 사전에
통째로 없는 읽기를 비용의 합(낱말마다 조금 더한다)이 가장 작게 되도록 낱말로 갈라, 그 **문장**을 첫 후보로 내고,
그다음 읽기 전체의 후보, 첫 낱말과 더 짧은 앞부분의 후보를 낸다. 읽기의 앞부분만 쓰는 후보를 고르면 나머지가
남고 그 후보가 곧바로 뜬다. 비용이 있는 사전은 판 3 으로 적고, 없으면 판 1·2 그대로라 옛 루브라키도 읽는다.
`rubrakey --import-dict` 는 다섯 칸(Mozc 꼴) 자료의 비용을 그대로 싣는다.

## 한도

| 무엇 | 한도 |
|---|---|
| `.rke` 파일 하나 | 1,048,576자, 낱말 20만 개 |
| 낱말 하나 | 511자 |
| 자판당 조합 / 층 / 매크로 / 매크로 단계 | 2048 / 16 / 8 / 128 |
| 조합 하나의 글자 | 255자 |
| 사전: 친 쪽 / 낼 글자 / 항목 | 32자 / 64자 / 50만 |
| 목록의 자판 | 제한 없음 (설정 파일이 적는 번호는 256 까지만 읽는다) |

## 메시지

모든 진단은 `파일:줄:칸: 수준: 메시지 [코드]` 꼴이고, 알려 줄 것이 있으면 `help:` 줄이 붙는다.
경고는 로드를 막지 않고, 오류는 막는다.

| 코드 | 뜻 | 할 일 |
|---|---|---|
| `E-RKE-OLD` | `.rke` 자판이 아니다 | 옮긴다: `rubrakey --convert old.jmt` |
| `E-RKE-HEAD` | 문장이 모르는 낱말로 시작하거나, 파일이 `rke 1.` 로 시작하지 않는다 | 철자를 본다. 첫 문장은 `rke 1.` |
| `E-RKE-FORMAT` | 더 새 판의 `.rke` 다 | 루브라키를 올린다 |
| `E-RKE-DOT` | 마지막 문장이 점으로 닫히지 않았다 | 문장마다 `.` 로 끝낸다 |
| `E-RKE-QUOTE` | 따옴표가 그 줄에서 닫히지 않았거나, 맨 `.`·`,` 를 글쇠나 값으로 썼다 | `"."`, `","` 로 적는다 |
| `E-RKE-ESCAPE` | 모르는 이스케이프이거나 글자가 아니다 | `\\ \" \' \n \t \u{hex}` |
| `E-RKE-SHAPE` | 문장의 꼴이 틀렸다 | 메시지가 꼴을 보여 준다. 예: `chord <keys> <action>` |
| `E-RKE-ZIP` | 글쇠 낱말과 값 낱말의 길이가 다르다 | 글쇠 하나에 글자 하나: `jamo rs ㄱㄴ.` |
| `E-RKE-PAIR` | 글쇠에 값이 없다 | 글쇠 뒤에 값을 적는다 |
| `E-RKE-COMBINE` | combine 낱말이 낱자 셋이 아니다 | `combine jong ㄱㅅㄳ.` |
| `E-RKE-GUARD` | 가드에 이름과 숫자 아닌 것이 들었다 | 부분 조건은 따로 `guard` 로 이름 붙인다 |
| `E-RKE-ACTION` | 이 동작이나 매크로 단계를 읽을 수 없다 | 위 동작 표를 본다 |
| `E-RKE-LIMIT` | 낱말·파일·조합 수·층 수가 한도를 넘었다 | 한도 표를 본다 |
| `E-RKE-MEMORY` | 메모리 부족 | - |
| `E-RKE-CONVERT` | 옮긴 자판이 같은 자판으로 다시 읽히지 않는다. 아무것도 쓰지 않았다 | 옛 파일과 함께 알려 준다 |
| `E-DICT-DUP` | 사전에 같은 키가 두 번 있다 | keep one of the two rows |
| `E-DICT-EMPTY` | 사전에 항목이 하나도 없다 | write one 'keys TAB output' line per entry |
| `E-DICT-KEY` | 친 쪽은 공백 없는 ASCII 여야 한다 | this is what is pressed on the keyboard |
| `E-DICT-HEAD` | Name(127)·License(255)·Version(63) 이 사전이 실을 수 있는 길이를 넘는다 | 출처는 여기 적고 전문은 사전 옆 파일에 둔다 |
| `E-DICT-KIND` | 모르는 사전 Type | Type = sequence |
| `E-DICT-LIMIT` | 항목이 한도(50만)를 넘는다 | - |
| `E-DICT-LINE` | 한 줄이 1023바이트를 넘는다 | one entry per line |
| `E-DICT-MAGIC` | 사전 원본이 아니다 (첫 줄이 JamotongData 1) | the first line must be 'JamotongData 1' |
| `E-DICT-MEMORY` | 메모리가 모자란다 | - |
| `E-DICT-OPEN` | 사전 원본을 열 수 없다 | - |
| `E-DICT-ROW` | 자료 줄은 키<탭>값 이어야 한다 (후보 사전은 <탭>비용 을 더할 수 있다 — 모든 줄에, 또는 하나도) | e.g. 'ka' then a tab then the letters it types |
| `E-DICT-VALUE` | 낼 글자를 쓸 수 없다 (이스케이프·서로게이트·길이) | write the letters directly or as \u{hex} |
| `E-DICT-VERSION` | 더 새 사전 원본 판 | update RubraKey to build it |
| `E-DICT-WRITE` | 사전 파일을 쓸 수 없다 (폴더 확인) | check that the folder exists and is writable |
| `E-JMB-KIND` | 구울 수 없는 자판 종류 | - |
| `E-JMB-MEMORY` | 메모리가 모자란다 | - |
| `E-JMB-WRITE` | 구운 자판을 쓸 수 없다 | check that the folder exists and is writable |
| `E-JMT-ACTION` | 모르는 동작이거나 뒤에 군더더기가 있다 | steps: text "...", key NAME [mods(...)], pointer ..., wait <ms>, with mods(...) / endwith |
| `E-JMT-ASCII` | ASCII 밖의 글쇠 | - |
| `E-JMT-BLOCK` | 블록(Begin/End) 짝이 맞지 않는다 | close the first block with End |
| `E-JMT-BUILTIN` | 이 내장 자판은 물려받을 수 없다 | ko_2bul keeps its rules in the engine, so it cannot be written as a file |
| `E-JMT-COUNT` | 개수가 맞지 않는다 | one spec per key, e.g. 'Key khj = C0 C2 C11' |
| `E-JMT-CYCLE` | Extends 가 돌고 있다 | remove the loop between these files |
| `E-JMT-DEPTH` | Extends 가 4단계보다 깊다 | flatten a level with 'rubrakey.exe --expand' |
| `E-JMT-DICT` | 사전 이름이 없거나 규칙에 맞지 않는다 | no folders in the name - the file lives beside the layout or in the dictionary folder |
| `E-JMT-DICT-BAD` | 사전을 쓸 수 없다 (깨짐·검사합) | - |
| `E-JMT-DICT-KIND` | 순차 사전이 아니다 | build it with 'Type = sequence' |
| `E-JMT-DICT-MISSING` | 적어 둔 사전을 찾지 못했다 | put it beside the layout or in the dictionary folder |
| `E-JMT-DUBEOL` | 두벌식에서는 쓸 수 없는 선언 | use C keys - dubeol turns them into finals from context |
| `E-JMT-DUP-CHORD` | 한 파일 안에 같은 조합이 두 번 (v3) | remove one of the two lines (in format version 3 this is an error) |
| `E-JMT-ENCODING` | UTF-8 이 아니다 | save the file as UTF-8 |
| `E-JMT-ENGINE` | Engine 이 없거나 모르는 엔진 | add 'Engine = sequence' |
| `E-JMT-EXTENDS-INCLUDE` | 조각 파일은 Extends 를 쓸 수 없다 | put Extends in the main layout file |
| `E-JMT-EXTENDS-TWICE` | Extends 는 한 줄만 | use Include for extra fragments |
| `E-JMT-EXTENDS-TYPE` | 기반 자판의 종류가 다르다 | extend a layout of the same kind |
| `E-JMT-FORMAT-NEWER` | 이 루브라키가 읽지 못하는 더 새 형식 판 | update RubraKey |
| `E-JMT-IDENTITY` | Identity 값이 잘못됐다 | remove 'Identity = passthrough' to remap keys |
| `E-JMT-INCLUDE` | Include 를 풀 수 없다 | - |
| `E-JMT-KEY-SYNTAX` | Key/Chord/Hold 줄의 문법 | e.g. 'Key j = 0' |
| `E-JMT-LEVEL` | 값이 허용 단계를 벗어난다 | see the limits table |
| `E-JMT-LIMIT` | 한도를 넘는다 (매크로·단계·문자열) | - |
| `E-JMT-LINE-LONG` | 한 줄이 255자를 넘는다 | split it into several lines (a key list can be written over several Key lines) |
| `E-JMT-MACRO` | 매크로 이름이나 블록이 잘못됐다 | define it first with 'Macro <name> ... EndMacro' |
| `E-JMT-MAP-LEN` | Map 의 좌우 길이가 다르다 | write one output character for each key, e.g. 'Map qwe = abc' |
| `E-JMT-OPEN` | 파일을 열 수 없다 | - |
| `E-JMT-BLOCK` | Begin/End 블록이 잘못됐다(지시문 없음·안 닫힘·중첩·짝 없는 End) | 한 번에 한 블록, 'End' 로 닫는다 |
| `E-JMT-PHYSKEY` | 물리 글쇠 이름이 잘못됐다 | use a US position, a scan code or a virtual-key name |
| `E-JMT-RANGE` | 값이 범위를 벗어난다 | bits 0..31; a key list takes consecutive bits from the start bit |
| `E-JMT-READ` | 파일을 읽다 실패했다 | save the file as UTF-8; the lines after this point were not read |
| `E-JMT-REQUIRES` | 이 자판은 더 새 루브라키를 요구한다 | update RubraKey |
| `E-JMT-REQUIRES-MISSING` | v3 파일인데 RequiresJamotong 이 없다 | add 'RequiresJamotong = 0.33.0' |
| `E-JMT-SEQ-INLINE` | 변환표는 자판 파일 안에 둘 수 없다 | put the entries in a dictionary source (.jdt), build it with 'rubrakey --build-dict' and write 'Dictionary = name.jdb' |
| `E-JMT-STRING` | 문자열 문법이 잘못됐다 | write text "..." with escapes \\" \\\\ \\n \\t \\u{hex} |
| `E-JMT-SYMBOL` | symbol 은 엔진이 있는 자판에서만, 그 엔진이 받는 것만 | v4: `engine hangul .` 에 낱자 글자나 map 에 있는 글쇠; v1~v3: 'Type = input' 과 'Engine =' 줄이 있는 자판. 조합 자판에는 엔진이 없다 |
| `E-JMT-TEXT-LONG` | 조합 하나의 글자가 255자를 넘는다 (옛 v2 문법은 23자) | 여러 `text` 단계의 매크로로 나눈다 |
| `E-JMT-TOO-LONG` | 파일이 2만 줄을 넘는다 | - |
| `E-JMT-CHORD-KEY` | v4 조합 자판에서 선언하지 않은 글쇠를 조합에 썼다 | declare them first: keys "arts" "eyio" . |
| `E-JMT-KIND` | v4 값의 갈래가 잘못됐다 (holdpolicy 등) | holdpolicy is interrupt or timeout |
| `E-JMT-SHAPE` | v4 폼의 모양이 잘못됐다 | write: chord "<keys>" be <action> . |
| `E-JMT-V4-MIX` | 함께 쓸 수 없는 것을 섞었다 | 두 벌(`map jamo`)이나 세 벌(`map cho/mid/jong`) 중 하나; 낱자 symbol 은 두 벌 자판에서만; `moachigi` 와 조합은 둘 중 하나; `moachigi` 는 `char` 를 받지 않는다 |
| `E-JMT-TYPE` | Type 값이 잘못됐다 | C = choseong, M = jungseong, T = jongseong |
| `E-JMT-TYPE-UNKNOWN` | 모르는 Type | Type must be static, hangul, chord or (format 3) input |
| `E-JMT-UNDECLARED` | Key 로 선언하지 않은 글쇠를 조합에 썼다 | declare every chord key first, e.g. 'Key j = 0' |
| `E-JMT-UNKNOWN-DIRECTIVE` | 이 자판 종류가 모르는 지시문 | check the spelling against the directive list |
| `E-JMT-VALUE` | 값이 잘못됐다 | passthrough = keys go through unchanged (like the built-in QWERTY) |
| `W-JMT-ABBREV-LONG` | Abbrev 가 4자보다 길다 | use 1 to 4 characters |
| `W-JMT-DUP-CHORD` | 같은 조합이 두 번 — 첫 줄이 쓰인다 (v1·v2) | remove one of the two lines |
| `W-JMT-EMPTY-LAYER` | 레이어에 조합이 없다 | remove it or give it chords |
| `W-JMT-IGNORED-LINE` | 모르는 줄을 무시했다 (v1 에서만) | in format 2 and later this is an error |
| `W-JMT-UNKNOWN-KEY` | 모르는 머리부 키 — 무시했다 | check the spelling; the message suggests the closest key |

## 함께 보기

- README: "사용자 자판" 절에 소개와 예제가 있다.
- `example.rke`, `example-dvorak.rke`, `example-chord.rke` 는 주석 단 예제로 함께 배포된다.
- [타자 연습장](https://rubidus-api.github.io/rubrakey/playground/)은 브라우저에서 `.rke` 를 읽으므로, 설치 전에 자판을 쳐 볼 수 있다.
