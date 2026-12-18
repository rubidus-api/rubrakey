[한국어](README.ko.md) | **English** — **RubraKey v2.1.0** — [Pages](https://rubidus-api.github.io/rubrakey/) — [MSI](https://github.com/rubidus-api/rubrakey/releases/download/v2.1.0/rubrakey-2.1.0.msi) · [ZIP](https://github.com/rubidus-api/rubrakey/releases/download/v2.1.0/rubrakey-2.1.0.zip) · [Cleanup tool](https://github.com/rubidus-api/rubrakey/releases/download/v2.1.0/rubrakey-cleanup-2.1.0.exe) · [Manual(en)](https://github.com/rubidus-api/rubrakey/releases/download/v2.1.0/rubrakey-manual-2.1.0-en.pdf) · [Manual(ko)](https://github.com/rubidus-api/rubrakey/releases/download/v2.1.0/rubrakey-manual-2.1.0-ko.pdf)

# <img src="docs/assets/icon.svg" alt="" width="32" height="32" align="absmiddle"> RubraKey

**A Korean (Hangul) input method for Windows 10 and 11 in pure C23 + WinAPI** — a TSF (Text
Services Framework) text service with no frameworks and no external libraries, for anyone who types
Korean on Windows and wants a small, offline IME whose keyboard layouts are plain text files.

> [!IMPORTANT]
> **Migrating from legacy Jamotong & Cleanup tools:**
> RubraKey is the Rubra-series rebranding of **[Jamotong](https://rubidus-api.github.io/jamotong_ime/en/)** ([GitHub repository](https://github.com/rubidus-api/jamotong_ime)), permanently split at v1.0.0 with independent Windows registration, paths, and icons. To cleanly remove RubraKey and/or legacy Jamotong:
>
> - **RubraKey Cleanup tool (removes RubraKey + optional Jamotong):** **[rubrakey-cleanup-2.1.0.exe](https://github.com/rubidus-api/rubrakey/releases/download/v2.1.0/rubrakey-cleanup-2.1.0.exe)** — removes every version of RubraKey, and tick **“Also remove legacy Jamotong”** to remove Jamotong in the same pass.
> - **Legacy Jamotong Complete Removal tool (v0.76.10):** **[jamotong-cleanup-0.76.10.exe (Pages)](https://rubidus-api.github.io/jamotong_ime/downloads/jamotong-cleanup-0.76.10.exe)** · **[GitHub Releases mirror](https://github.com/rubidus-api/jamotong_ime/releases/download/v0.76.10/jamotong-cleanup-0.76.10.exe)** — removes legacy Jamotong only without affecting RubraKey.

> [!NOTE]
> **2.0.0 changes the layout file format.** Layouts are now written as `.rke` (built as `.rkk`); the shipped layouts are already
> converted. A layout you wrote yourself as `.jmt` is no longer loaded: convert it once with `rubrakey --convert my-layout.jmt`
> or the manager's **File ▸ Convert an old .jmt layout**. See [`rke-format.md`](rke-format.md) and the
> [typing playground](https://rubidus-api.github.io/rubrakey/playground/custom.html) to try a layout before installing it.

## Why this IME

- No dependencies. C and the Win32 API only — no framework, no runtime, no external
  libraries. The product is two statically linked DLLs (64/32-bit) plus data files.
  Runs on Windows 10 and later.
- It picks the input path per host at runtime. Standard TSF documents get inline
  underlined composition; legacy (CUAS) documents get commit-only insertion with a
  floating preview. The decision key is the document-status flag the host itself
  declares, not the application name.
- A pass-through (direct input) mode. When enabled, no key is intercepted at all, so
  you can type Korean with the remote machine's IME across a remote-desktop session.
  Toggled from the tray menu or a shortcut.
- Layouts are data. Besides the built-in Dubeolsik and Sebeolsik, plain-text `.rke`
  files define static remaps, Hangul automata layouts, and chorded keyboards; a single
  settings export carries them to another machine.
- Practical hanja data, fully offline: 9,525 unique characters (100% of standard
  personal-name hanja), ~2,200 compound words, 6,832 meaning-reading entries.
- Install, uninstall, and upgrade without signing out.
- MIT licensed, with the entire implementation documented in a public field manual
  (`winapi-c-ime-manual.md`).

## Download

| | Latest release (direct download) |
|---|---|
| **RubraKey installer package (recommended)** | **[rubrakey-2.1.0.msi](https://github.com/rubidus-api/rubrakey/releases/download/v2.1.0/rubrakey-2.1.0.msi)** — double-click to install (English or Korean, you choose the folder). **One file**: tick Chinese Simplified, Chinese Traditional or Japanese on the features page to install them too (about 21 MB with all three); remove it from Installed apps |
| RubraKey zip (no installer) | [rubrakey-2.1.0.zip](https://github.com/rubidus-api/rubrakey/releases/download/v2.1.0/rubrakey-2.1.0.zip) — the same files, to place and register by hand (see [Installing and removing](https://rubidus-api.github.io/rubrakey/en/manual/manual-01-install.html)) |
| **RubraKey Cleanup tool (RubraKey & optional Jamotong)** | **[rubrakey-cleanup-2.1.0.exe](https://github.com/rubidus-api/rubrakey/releases/download/v2.1.0/rubrakey-cleanup-2.1.0.exe)** — removes **every version** of RubraKey from this PC: the installer, a registration without an installer (zip), and what they left; **tick the optional box if you also want to remove legacy Jamotong**, and tick the settings box only if you want your settings removed too. In a folder you unpacked the zip into it removes the `rubrakey*` files, and common names such as README or LICENSE only if the folder is named `RubraKey` or `rubrakey-<version>` and the program is in it (anything else, such as a source folder `rubrakey_ime`, is left in place and logged). Run it, approve the administrator prompt, Remove all; if it asks for a restart, restart and run it again |
| **Legacy Jamotong Cleanup tool** | **[jamotong-cleanup-0.76.10.exe (Pages)](https://rubidus-api.github.io/jamotong_ime/downloads/jamotong-cleanup-0.76.10.exe)** · **[GitHub mirror](https://github.com/rubidus-api/jamotong_ime/releases/download/v0.76.10/jamotong-cleanup-0.76.10.exe)** — standalone complete removal tool for legacy **[Jamotong](https://rubidus-api.github.io/jamotong_ime/en/)** ([GitHub](https://github.com/rubidus-api/jamotong_ime)) only (MSIs, language packs, zip/bat registrations, IMM32 `.ime`, registry); does not affect RubraKey |

All versions and release notes: [Releases](https://github.com/rubidus-api/rubrakey/releases)

Double-click the MSI: it asks for administrator rights once (an input method is registered machine-wide),
installs into `C:\Program Files\RubraKey` or a folder you choose, and never forces a restart. Then press
`Win+Space` and pick **RubraKey IME**. Silent install, the zip, upgrades, the install-folder rule and removal:
[Installing and removing](https://rubidus-api.github.io/rubrakey/en/manual/manual-01-install.html).
Without the installer (the zip): copy the files to an admin-only folder such as `C:\Program Files\RubraKey` and run
`rubrakey.exe --register` there from an administrator prompt; `rubrakey.exe --unregister` removes it again.

## Quick start

1. `Win+Space` → **RubraKey IME**. The first layout is English QWERTY; the **Hangul key** (also Right Alt
   or Shift+Space) switches to Korean Dubeolsik.
2. Type `gks` and you get `한`: the syllable being composed is underlined in the text, or shown in a small
   chip at the caret in apps that need it. Backspace removes one jamo at a time.
3. Press the **Hanja key** on a composed syllable (or on selected text) for hanja candidates.

| Function | Default binding(s) |
|---|---|
| Switch layout (Korean/English) | Hangul key, Right Alt (tapped alone), Shift+Space |
| Hanja / special characters | Hanja key |
| Unicode codepoint input | Ctrl+Alt+U |
| Open settings window | Ctrl+Alt+K |
| Pass-through (direct input) mode toggle | Ctrl+Alt+P (the tray icon's right-click menu toggles it too) |

Everyday use, remote desktop, the settings file and every option: [Everyday use](https://rubidus-api.github.io/rubrakey/en/manual/manual-02-everyday-use.html).

## Features

- **Two input paths, chosen per document**: standard TSF documents get underlined composition
  in the text; legacy (CUAS / IMM32-bridged) and short-lived documents, Chrome and Edge among them,
  get commit-only insertion with the syllable being composed in a floating chip at the caret (font
  face and size configurable). Clicking elsewhere commits the chip's syllable where it was typed.
- **Keyboard layouts**: built-in Dubeolsik (2-beolsik) and Sebeolsik (final), plus user
  layouts via `.rke` files (static remap / hangul automata / chord keyboard with layers,
  tap-hold and mouse actions — see [Custom keyboard layouts](https://rubidus-api.github.io/rubrakey/en/manual/manual-03-layouts.html)).
- **Hanja conversion**: compose a syllable and press the Hanja key — or **select text
  first, then press Hanja** (works in legacy apps too). The candidate window shows the
  meaning+reading (hunum), or the reading alone when a character has no hunum entry (never a
  bare `U+XXXX`). Reading data: ~9,525 unique characters (Unicode Unihan plus
  the Supreme Court personal-name hanja set — 100% coverage of standard name hanja,
  educational-basic-hanja first ordering) + ~2,200 words + 1,784 hunum entries.
- **Special characters**: consonant + Hanja key (Mieum = symbols, Siot = Greek,
  Jieut = Roman numerals, etc. — the familiar Korean IME convention).
- **Unicode codepoint input**: `Ctrl+Alt+U` → type hex (live glyph preview and character
  name — hunum/reading for hanja, otherwise the Unicode block) → Enter.
- **Configurable shortcuts**: every trigger (layout switch, Hanja, Unicode input,
  settings, pass-through mode) accepts **multiple bindings** (up to 8 per function).
- **Pass-through (direct input) mode**: a toggle (`Ctrl+Alt+P`, or the tray icon's right-click menu) that makes
  RubraKey stop intercepting keys entirely — for remote-desktop clients and similar.
  While on, the tray icon shows a silver dash (`--`) on the Rubra tile and even the layout-switch key passes through, so
  you type Korean with the remote machine's IME.
- **Manager app** (`rubrakey.exe`): a normal desktop app (appears in the taskbar and Task
  Manager) that opens/edits/validates `.rke` layout files, tests input without TSF, and
  opens the settings window. Not a tray/background process.
- Both 64-bit and 32-bit applications are supported (separate DLLs).
  Rubra-series `#9b1b30` keycap profile icon and matching per-layout tray tiles included.

## Background

It started with the right Shift key not working properly with the Korean input method in Chrome Remote Desktop. Instead
of working around it, the plan became an IME built the current way, on TSF; but the legacy IMM32 IMEs and their
compatibility layer, TSF, and apps of the newer UI system cross each other, and an IME that works correctly in every app
proved far harder than expected. The longer story is on the
[user manual site](https://rubidus-api.github.io/rubrakey/en/).

## Status

- Released as RubraKey v1.0.0; every version is listed under [Releases](https://github.com/rubidus-api/rubrakey/releases)
  and in [CHANGELOG.md](CHANGELOG.md).
- Inherited TSF engine and host verification baseline from Jamotong v0.76.10; RubraKey v1.0.0 Windows 11 VM smoke run is pending.
- Not checked: screen readers, the tray at 125/150 % scaling, Windows 10 hardware, and a code-signed build
  (the release files are **not code-signed yet**, so SmartScreen may warn on first run).

## Documentation

- **[User manual](https://rubidus-api.github.io/rubrakey/en/)** — install and remove, everyday use, settings, and writing your own `.rke`
  layouts ([한국어](https://rubidus-api.github.io/rubrakey/ko/)). A PDF of each edition is attached to the release.
- **[`rke-format.md`](rke-format.md)** — the complete `.rke` layout format reference ([한국어](rke-format.ko.md)).
- **[Typing playground](https://rubidus-api.github.io/rubrakey/playground/)** — practise with the shipped layouts in the browser,
  or [paste your own `.rke`](https://rubidus-api.github.io/rubrakey/playground/custom.html) and type with it before installing.
- **[`winapi-c-ime-manual.md`](winapi-c-ime-manual.md)** — building a Windows IME with nothing but WinAPI and
  C, starting from COM, with the trial-and-error record ([한국어](winapi-c-ime-manual.ko.md)).
- **`examples/minimal-tip/`** — a minimal working TSF IME (~200 lines) for people writing their first IME;
  the developer manual §0.5 walks through it.
- [CHANGELOG.md](CHANGELOG.md) — version history.

**Extensibility policy**: user keyboards are defined by the code-free `.rke` data format — no native code
runs from a layout. The DLL-plugin interface in `src/plugin_loader.h` is **experimental and disabled**
(never auto-loaded): a TIP loads into every host process, so injecting third-party code there is unsafe.

## Build

Cross-compiled with MinGW-w64 (on Linux):

```sh
make            # dist/rubrakey.dll (x64)
make win32      # dist/rubrakey32.dll (x86)
make configapp  # dist/rubrakey.exe (manager: .rke editor / settings / input test)
make cleanup    # dist/rubrakey-cleanup.exe (cleanup utility)
make stage      # build everything + copy redist/ into dist/
                #  -> dist/ holds the files to install (see Install: --register)
```

`redist/` contains the redistributable data required at runtime: the hanja reading
table (`hanja.txt`), the meaning/reading table (`hanja_hunum.txt`), a copy of the
Unicode License, and the sample and shipped `.rke` layouts.

## License

Code: [MIT License](LICENSE). RubraKey originated from Jamotong (v0.76.10) as part of the Rubra series
and is made by rubidus-api with AI assistance. Hanja reading data is derived from the Unicode Unihan
Database (Unicode License v3; notice bundled in the distribution), the Supreme Court
personal-name hanja public data (rutopio/Korean-Name-Hanja-Charset, MIT), and word
mappings from jemdiggity/hanja-wordlist (MIT; Korean↔hanja mappings only, no
definitions). The letters of the tray and language-bar icons are a hand-drawn dot font of this project (MIT, `src/icon_font8.h`); the glyph file `src/icon_font.h` is derived from the
[Spleen 5x8](https://github.com/fcambus/spleen) bitmap font
(Copyright (c) 2018-2026, Frederic Cambus; **BSD 2-Clause License**); the notice ships
in `src/icon_font.h` and in [COPYRIGHT.md](COPYRIGHT.md) (also shipped in the zip). No GPL/LGPL/CC BY-SA
material is used.
