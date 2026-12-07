# Languages

One setting picks the game language: **English / Français / Deutsch / Español / Русский (PS1) /
Русский (перевод) / Русский (AI, оригинальные голоса) / Українська / 简体中文**. It switches text, fonts, the sidebar art, speech and cutscenes together. An
optional *Advanced* mix takes each of Text / Voices / Cutscenes from any language. The player's game data supplies
the original assets at runtime; none of them is in the repository. OpenD2K adds its own Russian, Ukrainian and Simplified
Chinese text (the Chinese one with the Noto Sans SC font) and the optional downloads of its own Russian / Ukrainian AI
voices (below), which contain only voice files made for OpenD2K.

Code: `src/formats/language.*` (model, detection, file resolution, encodings; no SDL, tested by
`formats_test`), `src/platform/language.*` (the active language and the loaders), speech from the PS1
disc in `src/formats/ps1_sound.*` (docs/ps1-assets.md "Speech slots → PC sample names").

## Simplified Chinese (简体中文)

Choose **简体中文** on the initial data import screen or under **Options → Language**. You can also start the
game with `--text-language zh-CN` to change only the text. In Original graphics, use **Options → Language**
on the settings page. The bundled translation covers
the OpenD2K menus and HUD, the original campaigns' briefings and messages, and the nine Emperor missions. Voices,
cutscenes, untranslated keys and text printed into original artwork keep the English assets by default. In Enhanced
Options, the Advanced language controls still let you select other installed voices and cutscenes.
In Simplified Chinese, clear a name or save description stored in an older encoding before entering
non-ASCII characters. Edits to those fields preserve the old bytes unless the changed text could be
misread as UTF-8. In that case the game saves the displayed characters as UTF-8.
New player names are saved as UTF-8. Online and LAN names use UTF-8 when it fits the existing network
fields. Longer names can use the current interface's legacy code page if its display decoder reads
the entire name back correctly. Clients using another code page may display legacy bytes differently.
Room passwords are independent of the interface language. Updated clients preserve ASCII and
Windows-1252 password compatibility and use a separate UTF-8 encoding for other passwords. This
keeps different letters from sharing a password byte sequence between updated clients. For rooms shared with an older
Russian client, use an ASCII password. Chinese and Cyrillic passwords need updated clients on both ends.
LAN and Internet room lists display the host's advertised title. In the lobby, known stock maps and
matching campaign missions can display local titles. When a host resumes a campaign save, guests see
the advertised mission title because the save hash does not verify the host's current briefing.
The lobby also leaves the briefing blank for guests when the mission requests a custom text table
outside its shared mod files.

`assets/lang/zh-CN/text_zh-CN.tsv` contains UTF-8 values over the player's `Text.UIB`. Keep the original keys,
any `#n` suffix for a repeated key, format placeholders, and leading spaces. Use `¬` for a hard line break.
Long briefings and unit descriptions are original Chinese summaries. The terminology is in `glossary.tsv`.
The Emperor's `*.zh-CN.ini` files override only mission text. The bundled Chinese font supplies glyphs in both
the TrueType and original bitmap interfaces: `render::TtfFont` falls back to Noto Sans SC for a code point the Play
font lacks, and the bitmap-font pages (`render/text.cpp`, `classic_sidebar.cpp`) hand a string with CJK (or, in
Chinese, any text CP1252 cannot write) to the TrueType font at the bitmap font's height; every other language keeps
the bitmap glyphs byte for byte. The font (10.6 MB, size and SHA-256 pinned in `ttf_font.cpp`) is loaded on the first
glyph that needs it, not at startup; `TtfFont::hasChineseFont` only checks that the file is there with its size.
These files are included in every package: Windows / Linux / Flatpak (`cmake/Desktop.cmake`), the macOS app, iOS,
tvOS (`assets/lang/zh-CN` in the bundle) and the Android APK (`assets/lang/zh-CN` as APK assets, read with
`SDL_LoadFile`; `platform/bundled_asset.hpp`). The interface rows are `render/ui_text_zh_cn.inc` (keyed by the English
label) and `render/ui_text_option_help_zh_cn.inc` (keyed by the option's label); formats_test checks that every
English label and description has a row and no row is stale (`render::coverageGaps("zh-CN")`).

## Where each language's files come from

| Language | Text + fonts | Sidebar art | Voices | Cutscenes |
|---|---|---|---|---|
| English | `UI_DATA/Text.UIB`, `FONT.FNT`, `FONTCOL.FNT`, `bin/FONT.BIN` | `UI_ENG.R16` | `GAMESFXEng/` (else `GAMESFX/`) | `*_E.VQA` |
| Français / Deutsch / Español | `Text{Fre,Ger,Spa}.UIB`, `FONT{..}.FNT`, `FONTCOL{..}.FNT`, `bin/FONT{..}.BIN` | `ui_{FRE,GER,SPA}.r16` | `GAMESFX{Fre,Ger,Spa}/` (AUDs and its `SOUND.RS`) | `*_{F,G,S}.VQA` (else English) |
| Русский (перевод) | translation folder: `Ui_data/Text.uib` (CP1251), `font.fnt`, `fontcol.fnt`, `Bin/Font.bin` | `UI_RUS.R16` (in the Gruntmods data) | translation `GAMESFX/*.AUD` ("Stream" dub) | translation `MOVIES/*_E.vqa` (Russian dub) |
| Русский (PS1) | as Русский (перевод) (English without the folder) | `UI_RUS.R16` | the Russian PS1 disc's speech banks | the Russian PS1 disc's STR movies first |
| Русский (AI) | as Русский (перевод) (+ the text fixes), or OpenD2K's own text (`text_ru.tsv`, below) | `UI_RUS.R16` | OpenD2K's AI voice set `<pref>/Voices/ru-ai/GAMESFX/*.AUD` (optional download), else English | as Русский (перевод) |
| 简体中文 | Bundled UTF-8 overlay and Noto Sans SC; the player's English `Text.UIB` supplies the base table | `UI_ENG.R16` | English | English |

**The Emperor's own voice** (not original; docs/emperor-campaign.md G7, docs/ai-voices.md): OpenD2K ships the house-3
announcer and unit replies in `campaigns/emperor/voice/` (English) and `campaigns/emperor/voice/ru/` (Russian, same
file names), plus `voice/de|fr|es/` (unit replies) and `voice/uk/` (Ukrainian announcer and unit replies). `SoundBank` takes the Russian file first when the resolved speech language is one of the Russian ones
(`lang::isRussian(activeLanguage().sel.voices)`: Русский (перевод), Русский (AI), Русский (PS1), also through the
Advanced voices override), file by file, so a missing Russian line stays English; German / French / Spanish / Ukrainian
speech takes `de/` / `fr/` / `es/` / `uk/` the same way.

This mirrors the community patch (`ref/dune2000-sp-patches/src/multi-language.c`, `InitLanguage`:
dune2000.ini `[Options] Language=Eng|Fre|Ger|Spa|Rus` picks `text%s.uib`, `font%s.fnt`, `FontCol%s.fnt`,
`bin\font%s.bin`, `GAMESFX%s\` and `Movies%s\` when they exist) and the original
`Setup__LoadUI_LanguageFile` 0x460ec0 (`ui_%s.r16` with Text.UIB's `Language` value: ENG/FRE/GER/SPA).
The French, German and Spanish fonts in Gruntmods 1.6.7 are byte-identical to the English ones (Latin-1
accents at glyphs 0x80+). Each `Text<Lng>.UIB` names its own cutscene letter (`a_br03_f`).

### The Russian translation folder (`game/ru-pc` for the owner)
A Russian PC translation for v1.06: "Текст от Фаргус" (Fargus text and fonts) and "Озвучка от Stream"
(Stream voices, 251 AUDs with the PC names, 43 Russian-dubbed VQAs with `_E` names). Its instructions copy it
over a Gruntmods install and set `Language=Rus`. We use **only** text, fonts, voices and movies. Its old
`bin/*.bin`, `templates.bin`, maps and `Data.r16` stay unused, because they would break the Gruntmods rules and art.
Its `UI_gfx` has no Russian art (English Easy/Normal/Hard, the plain title without the Gruntmods credit),
and its UIL pages differ only on 4 Gruntmods-modified pages, so both come from the Gruntmods data.
The folder is found:
- in `Settings::translationDir` (data-folder page → *Translation folder…*, `--translation DIR`), else
- next to the game folder: `<Dune 2000>/../ru-pc` (also `ru_pc`, `Russian`).

`scanTranslation` searches up to 4 levels deep. It looks for a folder with `Ui_data/Text.uib` and `font.fnt`
(text), a `GAMESFX` folder with AUDs (voices) and a `MOVIES` folder with VQAs. So the original download
layout and a merged copy both work.

**Text keys.** Fargus' Text.uib has 898 keys; Gruntmods' Text.UIB has 994. The 96 missing Gruntmods
keys (Survival, Select Mission, the extra campaigns, ...) stay English, unless the fixes overlay (below)
translates them. The merge
(`lang::mergeTranslation`) keeps the **base table's order**, because mission messages index into
Text.UIB by number. It replaces values by key and appends keys that only the translation has. It never
takes `VersionNumber`: the Fargus file says "V 1.02 RUS", while the data is 1.06. Empty translated values
also keep the English text. A community mission's own TextUib keeps its own values, and only keys equal
to the English Text.UIB get translated. Repeated keys (348 × `CreditEntry`, `Barracks` twice, ...) merge by
position, and only when both files repeat them equally often.

**Text fixes.** `artpacks/lang/ru-fixes/Text.uib` (gitignored; built by `tools/ru_text_fixes.py`) corrects the
Fargus text and fills in the missing keys. It is applied by key over the Fargus table before the merge.
Setting: *Russian text: Fargus / Fargus + fixes / OpenD2K* (`russianText=fargus|fixes|opend2k`, default `fixes`; the
old `russianTextFixes=0` reads as `fargus`; `--ru-text fargus|fixes|opend2k`), for every Russian entry (перевод, PS1,
AI). Without a Fargus text folder the text is always OpenD2K's (when found); OpenD2K chosen but not found falls back
to Fargus + fixes.
Review and glossary of the fixes: docs/russian-translation-review.md.

### OpenD2K Russian text
OpenD2K's own Russian text (ROADMAP "0.0.4: our own Russian text"), so that Русский (AI) works without anyone's
Fargus files. Draft for the owner's review.

**Files** (in git; keys and Russian values only, never English game text, never Fargus text):
- `assets/lang/ru/glossary.tsv`: the fixed term list (houses, units, buildings, spice, game terms) with a note per
  term: `term<TAB>Russian<TAB>note`. Every translation uses these terms.
- `assets/lang/ru/text_ru.tsv`: the Text.UIB values. UTF-8, `key<TAB>value`, `#` comment lines. A plain `key` replaces
  every occurrence of the key in the English Text.UIB, `key#n` only the n-th one (1-based: `CreditEntry#12`, the two
  different `ServerBannedYou` / `NoNameEntered` / `DialModem` lines). `¬` is the game's line break; `%s` / `%d` and
  leading spaces (suffixes such as `PlayerLeft` that follow a player name) are kept.

**Rules.**
- Written from the English game text only (our loaders over `UI_DATA/Text.UIB`), never from the Fargus text or the
  ru-fixes overlay.
- Short strings (menus, unit / building / house names, status and mission messages, options, ranks, map and music
  titles, credit roles and copyright notices) are translated. Names in the credits stay as written.
- Rewrite long prose as our own short Russian summaries (3-6 sentences). Briefings state the situation and the
  goals. Descriptions explain the role of the unit or building. The original campaigns for Atreides, Harkonnen and
  Ordos have both the front-end briefings (`*Text2`) and the in-battle recaps (`IG_*Text2`). The `B_*` descriptions
  are covered too, along with the Gruntmods bonus campaign and Survival briefs. Westwood Online lobby names
  (`Lob_14_*`), movie file names (`mve_*`), URLs, version markers and mission codes are kept as written.
- `tools/ru_overlap_check.py FARGUS_TEXT_UIB` is the only code that reads Fargus: it lists our lines that equal a
  Fargus line, are similar to the same key's Fargus value (difflib ratio >= 0.85) or share a run of 4+ words with
  any Fargus line, printing only our side (`--show-fargus` for the owner's own look). Flagged longer lines are
  rewritten in our own words; lines of at most 3 words that are simply the standard term ("Отмена", "Боевой танк")
  are accepted.

**Loading.** `lang::Sources::ruOwnText` = `platform::findOwnText("ru", <ru-ai voice folder>)`: `<ru-ai voice folder>/text_ru.tsv` (the ru-ai
download carries it), else `assets/lang/ru/text_ru.tsv` next to the executable / the app's Resources / up to 5
parents / the working directory (development builds). `resolve()` sets `Resolved::ownTextTsv` (and no `textUib`);
`loadGameText` builds the table as `lang::applyOwnText(English Text.UIB, parseOwnText(tsv), 1251)` (the English
table's order, size and repeats kept, values converted to CP1251) and merges it like a translation (a mission's own
TextUib gets only the keys equal to the English text). Availability: Russian text counts as present with either the
Fargus text or `text_ru.tsv`.

**Fonts.**
- Enhanced / 3D: the game text that the modern UI draws with the embedded Play font (Cyrillic glyphs; CP1251 strings
  are decoded by `TtfFont::decode`) shows in Russian without any Fargus file: menus, briefings, the in-game panel and
  tooltips.
- Graphics: Original draws everything with the game's bitmap fonts (FONT.FNT for the pages, briefings and tooltips;
  FONTCOL.FNT for the in-game messages, the timer and Ready / Hold). Only the Fargus fonts have Cyrillic letters; with
  the Fargus folder present they are used as before. **Without them (or for any other CP1251 text) OpenD2K adds its
  own Cyrillic glyphs** to the player's fonts at load time (`formats/cyrillic_font.*`, called by
  `platform::loadGameFont` when the code page is 1251 and `Resolved::bitmapCyrillic` is false), so Russian shows in
  Russian in Graphics: Original without any translation file, instead of falling back to English.
  - **The glyphs** (2026-12-06): А-Я а-я Ё ё, the Ukrainian Є є І і Ї ї Ґ ґ, № and « » (the last two only when the
    font has none). They are drawn by OpenD2K as 1-pixel pixel art on the grid of the game's text font, measured
    from it but not copied: capitals rows 2-10 (baseline row 10), lower case rows 4-10, descenders to row 13, accents
    of Ё Й Ї Ґ in rows 0-1, widths 5-9 like the Latin letters. All Cyrillic letters are drawn by us, also the ones
    that look like Latin letters (А В Е К М Н О Р С Т Х, а е о р с у х, І і): a Russian word is then drawn in one
    consistent design, and nothing from the game's fonts is reused for them. Source: `assets/fonts/cyrillic/glyphs.txt`
    (ASCII art, one block per letter); `tools/make_cyrillic_font.py` writes `src/formats/cyrillic_glyphs.inc`
    (`--check` tells when it is out of date, `--png FILE` draws a preview sheet). Licence: GPL-3.0-or-later
    (assets/LICENSES.md).
  - **FONTCOL** gets the same shapes in its colour scheme, made in code: the ink takes palette index row + 1 (the
    vertical ramp of FONTCOL.FPL), and a one-pixel shadow (index 1) lies right, below and diagonally of every ink
    pixel; the glyph is one pixel wider than the shape, the cell 17 rows like the font's.
  - **Where they go:** a CP1251 code is mapped through the font's character map to a glyph code that no other
    character still uses: its own code when free (the English FONT.BIN sends the Latin-1 letters 0xC0..0xFF to the
    accented glyphs 0x80..0xBB, so 0xC0..0xFF are unused), else a glyph only those Latin-1 letters used. ASCII,
    digits and the punctuation CP1251 shares stay the game's own glyphs. English, French, German and Spanish are
    unchanged (the glyphs are added only for code page 1251).
  - `lang::bitmapFontsCyrillic` is now true for any CP1251 text; the Latin transliteration in `render/text.cpp` stays
    only as a safety net for a font that cannot take the glyphs (shorter than 14 rows). `Selection::bitmapFontsOnly`
    and the "|original" part of `languageKey` are gone: the graphics setting no longer changes the text language.
  - Text input on the Original pages (save names, player name) also takes Ё ё Є є І і Ї ї Ґ ґ in CP1251.
- The classic unit and building cards in the picture-book briefing use bitmap fonts in Enhanced and 3D too; they get
  the same glyphs.
- Skirmish uses the OpenD2K Russian Text.UIB label for maps with their stock name in `MultiplayerMaps.ini`.
  A different name supplied by the INI keeps its original spelling.

**Packaging.** `tools/release/package_artpack.sh` puts `assets/lang/ru/text_ru.tsv` into the `ru-ai-voices` extra
(`text_ru.tsv` next to `GAMESFX/`), so the game finds it in `<pref>/Voices/ru-ai`; `audit_artpack.py --kind voices`
allows it and rejects a value that looks English (3+ Latin words, no Cyrillic). The extra's description says
"voices + OpenD2K's own Russian text". No pack is built or uploaded by this step.

### Русский (PS1)
The Russian PS1 disc (`Settings::ps1Image`, data-folder page → *PS1 disc image…*, `--ps1`). It is
recognised by its `d2ktext.dat`, which writes Russian in Latin look-alikes ("XAPKOHHEH" = ХАРКОННЕН), and
by its speech banks (`satr.dat`). The speech replaces each PC speech file that has a PS1 slot (201 PC
names, at 6998 Hz). Lines the disc lacks (the `*_MAP*` campaign-map lines, game loaded/saved, the Ordos
saboteur) come from the Russian PC dub when the translation folder is present, else from the English
files; the Gruntmods mission lines S01..S18 stay English. SFX stay PC. The disc's movies play before any PC VQA. The PS1
UI text (192 strings) is not used; the Fargus text is. The English PS1 disc is not offered as a
language (its movies still fill in for missing PC cutscenes, as before).

### Русский (AI, оригинальные голоса)
Code `ru-ai`. Text, fonts, sidebar art and the text-fixes option are those of Русский (перевод); the
cutscenes are the translation folder's Russian-dubbed VQAs (else English; the Advanced overrides still
apply). The speech is OpenD2K's AI voice set: **Russian voices created with AI, similar to the original**, an
unofficial fan work (the wording used in the pack README, Options and the CHANGELOG).

**Download (0.0.3+, owner decision 2026-11-21).** The set is published as an optional extra of the art pack
manifest: `ru-ai-voices`, `OpenD2K-ru-ai-voices-pack-<v>.zip` (251 `GAMESFX/*.AUD`, about 4 MB, CC BY-NC-SA 4.0 from 0.0.4; CC BY-SA 4.0 in 0.0.3),
built by `tools/release/package_artpack.sh` from the owner's generated set (`--voices DIR`, default
`<pref>/Voices/ru-ai`; only `GAMESFX/*.AUD` is copied) and audited with `audit_artpack.py --kind voices`. Its
manifest entry has `"install": "ai-voices"`, so the game unpacks it into `defaultAiVoicesDir()` =
`<pref path>/Voices/ru-ai` (not `artpacks/`), writes `installed.ini` there and rebuilds the language sources
(`noteAiVoicesChanged`). Options → Art pack lists it under *Extras* (not part of "Get all for 3D"); hovering the row
shows its description. A folder there that the download did not write (a set generated with the tool: no
`installed.ini`) is never replaced (the download refuses, `--artpack-install` skips it). With `aiVoicesDir` set in
settings.ini the download still goes to the default folder.

**Text: voices only (0.0.3).** The 0.0.3 pack carries no text; from 0.0.4 it also carries OpenD2K's own Russian
text (`text_ru.tsv`, "OpenD2K Russian text" above). The Russian text is the translation folder's (Fargus) text, and
our `artpacks/lang/ru-fixes` overlay is built *on top of* it (`tools/ru_text_fixes.py` reads the Fargus Text.uib:
`text_ru.tsv` = 368 keys that differ from Fargus, 86 of them automatic edits of Fargus lines; `manual_ru.tsv` =
285 hand-written lines; the bitmap fonts with Cyrillic glyphs exist only in the Fargus folder). So no complete
Russian text of our own exists, and nothing Fargus-derived is shipped: without the player's translation folder
the AI voices play with English text (the pack README and the Options description say so).

The set is generated with OpenD2K's voice tools (`tools/voice/`, not part of the public source export); a set
generated locally into the same folder is used the same way.

- **Folder:** `SDL_GetPrefPath()/Voices/ru-ai` (`lang::findAiVoices`: its `GAMESFX/` with non-empty AUDs, or
  the folder itself), or settings.ini `aiVoicesDir` / `--ai-voices DIR`. The generator's `manifest.tsv`,
  `preview/` and `work/` are ignored.
- **Availability:** offered only when that folder has AUDs. Without it the entry is dimmed on the Original
  Language page and left out of the Enhanced row; its hint says "no AI voices: download them in Options > Art
  pack". With the voices but no translation folder the text is OpenD2K's own `text_ru.tsv` (also in
  Graphics: Original, with OpenD2K's own Cyrillic bitmap glyphs), or English when no `text_ru.tsv` is found.
- **Missing lines** (the Gruntmods `S01..S18` and new-unit voices, anything not generated) play the original
  English files, never the Stream dub or the PS1 disc. Silent files are skipped as for the Stream dub.
  SFX (`SOUND.RS`) stay the game's own.
- `--sound-test --language ru-ai` lists each speech sample's file: with the full set, all 141 speech samples of
  samples.uib come from the ru-ai folder, 54 SFX from SOUND.RS (7 are missing in the game data itself).

### Українська (Ukrainian)
Code `uk` (`--language uk`; `ua` is accepted as an alias everywhere a language code is read and stored as `uk`).
Contributed by nitogel (Kyrylo Liehotin, GitHub PR #70). **Text only**: OpenD2K's own Ukrainian text, laid over the English Text.UIB exactly as OpenD2K's Russian
text is (same format, same rules). Cutscenes are English. Voices: the original speech is English (there is no
Ukrainian dub; `resolve` takes the English `GAMESFX` folder), but Ukrainian counts as a voice language (offered
whenever the text is) so that `SoundBank` plays the Emperor announcer from `campaigns/emperor/voice/uk/`: 47 lines
generated with Piper TTS (local, MIT), voice `uk_UA-ukrainian_tts-medium` / mykyta, by
`tools/voice/emperor_announcer.py --lang uk` from `emperor_announcer_uk.tsv` (stressed vowels marked with U+0301,
which that voice needs), and the 12 Emperor unit replies, the same voice on the units' radio, by
`tools/voice/emperor_unit_radio.py --lang uk --engine piper` from `emperor_unit_radio_uk.tsv`. No Ukrainian file is
made from Yandex SpeechKit audio (its licence).

**Ukrainian voices** (`campaigns/emperor/voice/uk/`, GitHub PR #70): the Emperor announcer (47 events) and the 12 unit
replies (`ISELn` / `ICONFn` / `VSELn` / `VCONFn`), all Piper `uk_UA-ukrainian_tts-medium` / speaker mykyta (local; its
dataset is CC0), made by `tools/voice/emperor_announcer.py --lang uk` and `emperor_unit_radio.py --lang uk --engine
piper`. (A first version of the unit replies was cloned from our Russian replies with FireRedTTS3; nitogel replaced it
with Piper so that nothing Ukrainian derives from Yandex SpeechKit audio.) With Ukrainian speech the Emperor plays this
announcer instead of the game's Harkonnen advisor, and the Sardaukar uses these trooper lines.

**Ukrainian AI voices** (the original speech, optional): `<pref path>/Voices/uk-ai/GAMESFX/*.AUD`
(`Sources::ukVoicesDir`, `defaultAiVoicesDir("uk-ai")`; a portable build: `Voices/uk-ai` next to the program). When
present, Ukrainian takes it as its voices folder, file by file (a missing sample plays the English original). The
player can make it locally with `tools/voice/uk_ai_voices.py --out <that folder>` (Piper by default; `--engine firered`
clones the original characters' voices from the player's own English speech files, with Seed-VC (GPL-3.0) for some
lines - all on the player's machine).

**The shipped set is nitogel's** (owner 2026-12-07): the 250 lines he generated on his machine with `uk_ai_voices.py` (Dec 6) and attached to PR #70, as he asked, under CC BY-NC-SA 4.0 (`OpenD2K-uk-ai-voices-pack-0.0.6.zip`, audit PASS; Whisper: 26 lines misheard vs 35 in our own review1 build; some lines are 3-5 dB off the original's level). First published on the 0.0.6-test2 pre-release.

**Download (0.0.5+, built 2026-12-06).** Like the Russian set: the art pack
manifest's optional extra `uk-ai-voices`, `OpenD2K-uk-ai-voices-pack-<v>.zip` (all 250 `GAMESFX/*.AUD`, 3.6 MB, speech only: the
Ukrainian text ships with the game), CC BY-NC-SA 4.0, built by `tools/release/package_artpack.sh --extras "...
uk-ai-voices" [--uk-voices DIR]` (default `<pref>/Voices/uk-ai`; not in the default `--extras` list) and audited with
`audit_artpack.py --kind voices`. Its manifest entry has `"install": "ai-voices-uk"` (`formats::kInstallAiVoicesUk`,
`aiVoicesSet()` = "uk-ai"), so the game unpacks it into `defaultAiVoicesDir("uk-ai")`, writes `installed.ini` there
and rebuilds the language sources; a folder there without `installed.ini` (a set the player generated) is never
replaced, as for ru-ai. A new install kind on purpose: 0.0.3 / 0.0.4 drop an extra whose kind they do not know,
where "ai-voices" would have put the Ukrainian set into their Russian folder. Options → Art pack lists it under
*Extras*; after the download the page says where it is used (Options → Language → Українська).
How the set is made (2026-12-06): `tools/voice/uk_ai_refs.py` cuts the FireRed references (`<SET>.wav/.txt`, the
Atreides announcer's `AI.vc.wav`) from the player's GAMESFXEng; `uk_ai_voices.py --engine firered --orig GAMESFXEng`
with nitogel's settings (4 bootstrap rounds, the Atreides announcer by Piper Tetiana + Seed-VC); FireRedTTS3-Base
weights cast to bfloat16 (`scripts/convert_to_bf16.py` of the Apple Silicon fork, commit 6a50490: exact bf16
rounding, 5.8 GB on disk); then `tools/voice/uk_ai_check.py` (whisper.cpp large-v3-turbo `-l uk`: CER per line against
the text, length and leading silence against the original, level, clipping; `--work` also the raw takes, to tell a bad
take from a line the radio / robot effects make hard to hear) and the TSV's `seed=` for the lines that failed (4 seed
candidates each, scored by Whisper and length). With `--orig` the finished lines start no later than the originals
and are levelled to their speech loudness (peak under -1 dBFS). Result (2026-12-06): 242 lines, median CER 0.08; 8 were left out (A_FSEL4, H_ISEL1, O_SSEL3: every take ran away; the
Ordos crew O_VCONF1-3 / O_VSEL1 / O_VSEL3: its bootstrap's 3rd round ran to 13.8 s and the 4th broke off). Round 2
(2026-12-07): all 250 lines, median CER 0.08. The Ordos crew's bootstrap with `bootseed=77` (rounds 5.3 / 4.5 / 4.2 /
4.5 s, Whisper reads the last one's text); A_FSEL4 and G_SSEL3 `seed=707`; H_ISEL1, O_SSEL3 (FireRed ran away on
every one of 16 seeds / respellings), O_ESEL1 (heard «Все не так»), O_ICONF2 («Хараст» in every FireRed take),
O_VCONF1 and O_VSEL1 `vc=1`. Candidates were scored by Whisper CER on the raw take, its length (a take over 2.5x the
original's voice, or Whisper text like «Дякую за перегляд» / «субтитри», counts as run away) and CAM++ speaker
similarity to the set's English reference. 35 lines Whisper mishears wait for a native speaker (nitogel); for most
Ordos and radio lines the raw take reads right and only the effects confuse Whisper. FireRedTTS3 in bf16 needs about 7 GB of RAM, and on the 24 GB Mac the swap grew by
2-4 GB while it ran: keep that much disk free. Licences: FireRedTTS3 code + weights Apache-2.0; Piper MIT, the `uk_UA-ukrainian_tts` voice's
dataset CC0; Seed-VC code and its weights (Plachta/Seed-VC) GPL-3.0, with whisper-small (Apache-2.0), BigVGAN v2
(MIT) and CAM++ (Apache-2.0) inside it. GPL-3.0 covers the program and the weights, not what they output, so it does
not decide the pack's licence (CC BY-NC-SA 4.0 as the Russian set); the same holds for Apache-2.0 / MIT / CC0. CP1251 has the
Ukrainian letters (і ї є ґ), so the text is CP1251 like Russian (`codepageOf`).

**Chinese AI voices** (Simplified Chinese, the original speech, optional; 2026-12-07, for zhouyq's Chinese text, PR #72):
`<pref path>/Voices/zh-ai/GAMESFX/*.AUD` (`defaultAiVoicesDir("zh-ai")`), the same 250 lines as the Ukrainian set, made
the same way with `--lang zh`: `uk_ai_voices.py --lang zh --engine firered` (lines `tools/voice/zh_ai_voices.tsv`, our
own translation with the PR #72 glossary terms; no stress marks), `uk_ai_refs.py --lang zh --no-vc` (the English
references; without `AI.vc.wav` the Atreides announcer is cloned by FireRed like the others), `uk_ai_check.py --lang zh`
(whisper `-l zh` with a Simplified-Chinese prompt; Traditional characters folded by a small table; with pypinyin installed
the failure test uses the toneless pinyin syllable error rate, so a homophone Whisper picks for 厄崔迪 / 哈克南 is not
counted as a wrong sound; Whisper's made-up subtitle phrases (字幕, 订阅, 谢谢观看, ...) fail a line). FireRedTTS3 is told
`language="Chinese"`; the bootstrap says about 30 characters (about as long as 90 Ukrainian letters) and has **2** rounds,
not 4: every round blurred FireRed's Mandarin a little more (Whisper pinyin error on a 19-line test: 4 rounds mean 0.98,
2 rounds 0.35, 1 round 0.34). The Piper fallback (`vc=1`) is `zh_CN-chaowen-medium` (dataset CC0; it needs
`piper-tts[zh]`, g2pW pinyin) - the other Piper zh voices are not free: huayan's dataset licence is unknown, xiao_ya's
(data-baker BZNSYP) is non-commercial. Download: extra `zh-ai-voices`, install kind `ai-voices-zh`
(`formats::kInstallAiVoicesZh`, `aiVoicesSet()` = "zh-ai"), `package_artpack.sh --extras zh-ai-voices [--zh-voices DIR]`,
CC BY-NC-SA 4.0 like the other sets, not in the default `--extras`, not shipped yet (the owner decides).
Result (2026-12-07): all 250 lines, `OpenD2K-zh-ai-voices-pack-0.0.5.zip` 3.4 MB (audit --kind voices passes). Whisper on
the finished files: median CER 0.16, toneless pinyin error median 0.00 / mean 0.31; on the raw takes 22 lines are still
over 0.2 pinyin error. 43 lines got a `seed=` (4 candidates each, scored by the raw take's pinyin error and length) and 13
`vc=1` (Piper chaowen + Seed-VC; 长官 kept coming out as 战官 / 真冠, the Harkonnen countdown). Most remaining
"failures" read right on the raw take and are only Whisper being confused by the radio / Ordos comb effect (it then
invents subtitle text); the rest are names it does not know (耐布, 夏胡鲁, 比拉凯法, 厄崔迪, 哈克南) and very short
lines (嗯, 陛下, 大人). Waiting for a native speaker: zhouyq (review set without game audio). Emperor (below): 59 lines,
pinyin error median 0.00 / mean 0.17; 18 got a `seed=`, 7 very short ones were reworded (正在警戒, 已经取消, 游戏已载入,
沙虫袭击, 收到命令, 遵命，长官, 马上出发). The Emperor territory-map lines MAP1..MAP10 (`emperor_announcer.py --map --lang zh`,
`emperor_map_zh.tsv`) use the announcer's bootstrap clip (same voice); pinyin error mean 0.04, max 0.12. Licences: FireRedTTS3 Apache-2.0; Piper MIT, zh_CN-chaowen dataset CC0 (fine-tuned from the hifi_tts_92
voice, Hi-Fi TTS CC BY 4.0), uk_UA-ukrainian_tts and de_DE-thorsten datasets CC0; Seed-VC GPL-3.0 (covers the program,
not its output); pypinyin MIT (check only).
Wiring (branch `zh-voices-wiring`, on top of the Chinese text port): `Sources::zhVoicesDir`; Chinese speech is available
with the Chinese text (as Ukrainian): the zh-ai set file by file, else English; the Emperor speaks Chinese from
`campaigns/emperor/voice/zh-CN/` (`SoundBank`, `emperorAnnouncer`).
**Emperor campaign in Chinese** (ours, ships with the game): `campaigns/emperor/voice/zh-CN/` - the 47 announcer events
(`emperor_announcer.py --lang zh`, `emperor_announcer_zh.tsv`) and the 12 unit replies (`emperor_unit_radio.py --lang zh
--engine firered`, `emperor_unit_radio_zh.tsv`), FireRedTTS3 in Mandarin zero-shot from Piper takes of CC0-dataset voices
(announcer and infantry: the Ukrainian `mykyta` lines; crew: German `thorsten`), 2 Chinese bootstrap rounds, then the same
processing / radio as the other languages. No original game audio and no SpeechKit audio is used for them. Lines whose
take Whisper misread got a `seed=N` (third TSV column).

**Files** (in git, our own text, CC BY-NC-SA 4.0):
- `assets/lang/uk/text_uk.tsv`: every key of `assets/lang/ru/text_ru.tsv`, in the same order, plus keys the Russian
  text lacks (`formats_test` checks this, and that every value converts to CP1251). Briefings: OUR OWN short
  briefing (3-6 sentences, situation and goals, the same rule as the Russian text) for all 27 campaign missions
  (`AM1Text2` .. `OM9Text2`) and their `IG_` copies shown in the battle (the text up to the objective), and OUR OWN
  short descriptions of all 36 units and buildings (`B_*`, in the game's layout: requirement, weapon or purpose,
  range, speed, armour). The Gruntmods campaign briefings stay English.
- `assets/lang/uk/glossary.tsv`: the Ukrainian term list (spice = прянощі, sietch = січ, ...).
- `campaigns/emperor/E?V1.uk.ini`: the Emperor campaign (docs/campaign-localization.md; `campaignSuffix` = `uk`).
- `src/render/ui_text_uk.inc`: our own Enhanced UI words and the option hover descriptions, `{English, Ukrainian}`
  rows. This table is kept apart from the five-column rows of the other `ui_text_*.inc` files. A key missing here
  stays English; `formats_test` (`render::ukrainianCoverageGaps`) fails when an English label or description of the
  other tables has no Ukrainian row, or a Ukrainian row's key no longer exists - **a new UI string needs its
  Ukrainian row too** (or the test says which).

**Loading.** `lang::Sources::ukOwnText` = `platform::findOwnText("uk")`: `assets/lang/uk/text_uk.tsv` next to the
executable / the app's Resources / up to 5 parents / the working directory. Unlike the Russian text, it ships with
the game: `cmake --install` (Windows / Linux / Flatpak), the macOS bundle, the iOS and tvOS apps copy `assets/lang/uk`;
the Android APK carries it as the asset `lang/uk/text_uk.tsv`, which `findOwnText` copies to `<pref>/lang/uk/` (APK
assets are no files).

**Fonts.** Enhanced / 3D draw with the embedded Play font, which has the Ukrainian letters. Graphics: Original and the
pages drawn with a bitmap font in Enhanced too (campaign screens, classic .uil pages) use OpenD2K's own Cyrillic bitmap
glyphs, which include Є є І і Ї ї Ґ ґ ("Fonts" above). Only if a bitmap font without Cyrillic still draws Ukrainian
text is it written in Latin letters by the Ukrainian national transliteration (2010: г h, и y, і i,
ї yi / i, є ye / ie, ґ g, ь dropped, зг zgh; `lang::setTranslitUkrainian`,
set with the text language), not the Russian table.

## Encodings
Text stays as the bytes of the files. Latin text is CP1252 (Latin-1); Russian text is **CP1251**. The
game's bitmap fonts draw bytes through their `FONT.BIN` character map (`formats/font.hpp`). The Fargus
`Font.bin` maps CP1251 А..я (0xC0..0xFF) to the Cyrillic glyphs 0x80..0xBF of its `font.fnt` /
`fontcol.fnt`, and keeps ASCII as is. So the path UIB bytes → charMap → glyph works unchanged in the
Original pages (`uil_view`), the Enhanced UI (`render/text`, `ui.*`), tooltips, mission messages
(FONTCOL), briefings, and the campaign and score screens. The translation writes 0x92 (’) as its
apostrophe, but its map draws that byte as a space, so we map it to `'`.

**Per-source code pages.** Text that is not the language's string table carries its own code page
(`lang::detectCodepage`: UTF-8 when the bytes are valid UTF-8, CP1251 when Cyrillic letters outnumber the
ASCII ones, else CP1252). Community mission .ini names / authors / briefings (`MissionIni::codepage`), a
mission's own TextUib, intel .txt files and MultiplayerMaps.ini names are converted to UTF-8 in the catalog;
the mission's `[Text]` / `[Sides]` and Players/*.ini names are recoded to the active code page for the battle,
and the untranslated values of Text.UIB / a mission TextUib are recoded to the language's code page when the
table is merged. The Play font draws UTF-8 as is; the bitmap fonts convert UTF-8 to the active code page on
the way in (`lang::forBitmapFont` in `render/text.cpp`), so "Coup de Grâce" (FEYS14V2.ini) shows "â" with a
Latin font and "Grace" with the Fargus Cyrillic font, never "Grвce".

The strings we write ourselves go through `lang::toCodepage(utf8, cp)`:
- **Typed text:** SDL's UTF-8 is converted (player name, save names, high scores); Cyrillic can be typed
  in Russian.
- **Language names:** each name shows natively when the current font can write it ("Русский (PS1)" with
  the Cyrillic font). Otherwise the English name shows ("French" under the Russian font, which has no ç).
- **Upper case:** `lang::upper` handles CP1251/CP1252 upper case (for any display upper-casing).
- **Our own UI words**: the Enhanced UI (menus, in-game panel, tooltips, pause menu, options, cheats incl. the
  placement hint on the battlefield, community pages) is translated by `render/ui_text.*` (UTF-8, Play font).
  Some OpenD2K controls on the Original pages also use these strings with the Cyrillic bitmap fonts.

## Settings and UI
`settings.ini`: `language=en|fr|de|es|ru-ps1|ru-pc|ru-ai|uk|zh-CN`, the Advanced overrides
`languageText` / `languageVoices` / `languageMovies` (empty = follow `language`), `translationDir`,
`aiVoicesDir` (empty = `<pref path>/Voices/ru-ai`) and `russianText=fargus|fixes|opend2k`.
- **Enhanced Options:** a *Language* row offers every language with at least one part available. Below
  it, the Advanced rows *Text | Voices* and *Cutscenes*, plus a hint when the pick lacks something
  ("needs the Russian PS1 disc image"). The row shows "Русский (AI)" (the full name does not fit).
- **Original SETTINGS page:** *Game Settings* and *Language* share a row as half-width buttons. Language
  opens our page `D2K_LANGUAGE`, built from loadmis.uil and Load.uil widgets: the languages on the left
  (dimmed without sources), and on the right what the selected one gives and from where. *Select* applies
  it (screenshot name `language`).
- **Applying a change:** it takes effect in the front end. App sees the language key change, then reloads
  the menu font, texts, sound bank and movie names and returns to the options page. A running battle
  keeps its language until the next start.
- **Command line:** `--language CODE`, `--text-language` / `--voices-language` / `--movies-language CODE`,
  `--translation DIR`, `--ai-voices DIR`, `--ps1 IMAGE`. `--sound-test` logs where the speech of the active language
  comes from and exits. `D2K_SOUND_LOG=1` logs each sample's file while playing.

## Gaps
- Fargus without the text fixes leaves the 96 Gruntmods-only keys in English.
- Without the Fargus campaign texts, the campaign briefings and mission messages that OpenD2K's Russian text does not
  cover stay English (in every graphics mode); the Cyrillic bitmap glyphs only change how Russian is drawn.
- The Stream dub's `*_MAP*` and `*_PRMRY` files are silent placeholders, so Russian (PS1) plays silence for
  the campaign-map lines (docs/russian-translation-review.md, open points).
- French, German and Spanish cutscenes need the Gruntmods cutscene installer for that language (data
  page → *Choose installer*). Until then the English movies play.
- Russian (PS1) has one voice set for all houses (the disc's Harkonnen/Ordos banks copy Atreides). The
  Ordos saboteur lines and the `*_MAP*` briefing lines come from the Stream dub (or English).
