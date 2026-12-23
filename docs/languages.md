# Languages

One setting picks the game language: **English / Français / Deutsch / Español / Русский / Русский (PS1) /
Русский (перевод) / Українська / 简体中文 / Nederlands / Polski**. It switches text, fonts, the sidebar art, speech and cutscenes
together. An
optional *Advanced* mix takes each of Text / Voices / Cutscenes from any language. The player's game data supplies
the original assets at runtime. OpenD2K adds Russian, Ukrainian, Dutch, Polish and Simplified Chinese text (the Chinese one with
the Noto Sans SC font). Optional AI speech packs cover Russian, Ukrainian, Simplified Chinese and Dutch.

Code: `src/formats/language.*` (model, detection, file resolution, encodings; no SDL, tested by
`formats_test`), `src/platform/language.*` (the active language and the loaders), speech from the PS1
disc in `src/formats/ps1_sound.*` (docs/ps1-assets.md "Speech slots → PC sample names").

> **0.0.6 (owner 2026-12-08, at zhouyq's request, GitHub #72):** the Chinese Emperor voices in `campaigns/emperor/voice/zh-CN/` are switched off (SoundBank no longer picks the zh-CN folder); with Chinese speech the Emperor campaign plays the English set. The files stay for later; zhouyq was asked whether he'd make the Mandarin Emperor lines locally.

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
| Français / Deutsch / Español | `Text{Fre,Ger,Spa}.UIB`, `FONT{..}.FNT`, `FONTCOL{..}.FNT`, `bin/FONT{..}.BIN`; on a CD in that language the plain `Text.UIB` and fonts (below, "Non-English CDs") | `ui_{FRE,GER,SPA}.r16` | `GAMESFX{Fre,Ger,Spa}/` (AUDs and its `SOUND.RS`); on that CD `GAMESFX/` | `*_{F,G,S}.VQA` (else English) |
| Русский (перевод) | translation folder: `Ui_data/Text.uib` (CP1251), `font.fnt`, `fontcol.fnt`, `Bin/Font.bin` | `UI_RUS.R16` (in the Gruntmods data) | translation `GAMESFX/*.AUD` ("Stream" dub) | translation `MOVIES/*_E.vqa` (Russian dub) |
| Русский (PS1) | as Русский (перевод) (English without the folder) | `UI_RUS.R16` | the Russian PS1 disc's speech banks | the Russian PS1 disc's STR movies first |
| Русский | OpenD2K's own text (`text_ru.tsv`, shipped with the game, below), or the translation folder's (+ the text fixes) per the Russian text option | `UI_RUS.R16` | OpenD2K's AI voice set `<pref>/Voices/ru-ai/GAMESFX/*.AUD` (optional download), else English | the translation folder's Russian dub, else English |
| Nederlands | Bundled Dutch overlay on the player’s English `Text.UIB` | `UI_ENG.R16` | Optional `Voices/nl-ai/GAMESFX` with English fallback, plus Dutch Emperor speech | English |
| Polski | Bundled Polish UTF-8 overlay | `UI_ENG.R16` | Optional Polish pack for stock and Emperor speech, English fallback | Optional Polish dialogue over English VQA |
| 简体中文 | Bundled UTF-8 overlay and Noto Sans SC; the player's English `Text.UIB` supplies the base table | `UI_ENG.R16` | English | English |

**The Emperor's own voice** (not original; docs/emperor-campaign.md G7, docs/ai-voices.md): OpenD2K ships the house-3
announcer and unit replies in `campaigns/emperor/voice/` (English) and `campaigns/emperor/voice/ru/` (Russian, same
file names), plus `voice/de|fr|es/` (unit replies) and `voice/uk/` (Ukrainian announcer and unit replies). `SoundBank` takes the Russian file first when the resolved speech language is one of the Russian ones
(`lang::isRussian(activeLanguage().sel.voices)`: Русский, Русский (перевод), Русский (PS1), also through the
Advanced voices override), file by file, so a missing Russian line stays English; German / French / Spanish / Ukrainian
speech takes `de/` / `fr/` / `es/` / `uk/` the same way. Dutch speech uses `nl/` the same way, including territory-map announcements (Simplified Chinese `zh-CN/` is off for 0.0.6, see above).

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

**Art fixes.** `formats/ui_art_fixes.*` corrects spelling errors drawn into the original language art after
`ui_<lng>.r16` loads (in memory; game files are never changed): ui_SPA.r16 frame 49 "MISIÓN COMPLIDA" -> "CUMPLIDA"
(GitHub #74). Each fix checks the exact original frame (size + FNV-1a). `--game-end won|lost` makes a one-frame run
draw the game-end banner (screenshots). **UIL text keys** are looked up like GetTextID 0x48dc10: case-insensitive
(lo2mis2.uil asks for `B_raider`, Text.UIB has `B_Raider`).
Review and glossary of the fixes: docs/russian-translation-review.md.

### OpenD2K Russian text
OpenD2K's own Russian text (ROADMAP "0.0.4: our own Russian text"), so that Russian works without anyone's
Fargus files. Since 0.0.6 it ships with the game and is the text of the plain **Русский** entry (below).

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

**Loading.** `lang::Sources::ruOwnText` = `platform::findOwnText("ru", <ru-ai voice folder>)`: the game's own
`assets/lang/ru/text_ru.tsv` next to the executable / the app's Resources / up to 5 parents / the working directory
(Android: the APK's `lang/ru`, copied to `<pref>/lang/ru`), else `<ru-ai voice folder>/text_ru.tsv` (the copy in the
ru-ai download). The game's copy wins (0.0.6): it is always the one the build was made with, while a download may be
older; the download's copy only matters for a build without its assets. `resolve()` sets `Resolved::ownTextTsv` (and no `textUib`);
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

**Packaging.** Since 0.0.6 `assets/lang/ru/` (text_ru.tsv + glossary.tsv) is installed with every build exactly like
`assets/lang/uk/`: `cmake/Desktop.cmake` (Linux / Windows folders, Flatpak), the macOS bundle's `Resources/assets/lang/ru`
(CMakeLists.txt POST_BUILD, `D2K_LANG_ASSETS` relink), `cmake/IOSApp.cmake`, `cmake/TVOSApp.cmake` and the Android APK
(`android/app/build.gradle` copyD2kAssets: `lang/ru`). `tools/release/package_artpack.sh` still puts a copy into the
`ru-ai-voices` extra (`text_ru.tsv` next to `GAMESFX/`) for 0.0.4 / 0.0.5, which read it from `<pref>/Voices/ru-ai`;
`audit_artpack.py --kind voices` allows it and rejects a value that looks English (3+ Latin words, no Cyrillic). The
extra's description says "voices + OpenD2K's own Russian text". No pack is built or uploaded by this step.

### Русский (PS1)
The Russian PS1 disc (`Settings::ps1Image`, data-folder page → *PS1 disc image…*, `--ps1`). It is
recognised by its `d2ktext.dat`, which writes Russian in Latin look-alikes ("XAPKOHHEH" = ХАРКОННЕН), and
by its speech banks (`satr.dat`). The speech replaces each PC speech file that has a PS1 slot (201 PC
names, at 6998 Hz). Lines the disc lacks (the `*_MAP*` campaign-map lines, game loaded/saved, the Ordos
saboteur) come from the Russian PC dub when the translation folder is present, else from the English
files; the Gruntmods mission lines S01..S18 stay English. SFX stay PC. The disc's movies play before any PC VQA. The PS1
UI text (192 strings) is not used; the Fargus text is. The English PS1 disc is not offered as a
language (its movies still fill in for missing PC cutscenes, as before).

### Русский (code `ru`; before 0.0.6: Русский (AI, оригинальные голоса), `ru-ai`)
**Always offered (0.0.6; owner 2026-12-08, after a Russian streamer's language list showed no Russian at all: he had
no translation folder, no Russian PS1 disc and no AI voices).** Like Українська: OpenD2K's own Russian text
(`text_ru.tsv`, shipped with the game), English speech and cutscenes, unless better Russian sources exist:
- **Speech:** OpenD2K's AI voice set when installed (below), lines it lacks in English; without it the English speech.
  Either way it counts as a Russian voice language (`Availability::voices` follows the text), so the Emperor announcer
  and unit replies play from `campaigns/emperor/voice/ru/`.
- **Text:** OpenD2K's own text; with a translation folder the Russian text option (Fargus / Fargus + fixes / OpenD2K)
  chooses, as for the other Russian entries. Fonts: the Fargus fonts when present, else the game's fonts with OpenD2K's
  own Cyrillic glyphs, so Graphics: Original shows Russian too.
- **Cutscenes:** the translation folder's Russian-dubbed VQAs when present, else English (the Advanced overrides apply).
- **Not offered** only when there is no Russian text at all (a build without its assets and no translation folder);
  with only the AI voices it is still offered (English text, AI speech) as before.

**One entry, not two** (the AI-voices entry became the plain one): a separate "Русский" next to "Русский (AI)" would
have been the same language twice once the voices are installed, so the AI voices are now a part of Русский, like the
optional Ukrainian AI set is of Українська. Русский (перевод) and Русский (PS1) stay as they were, but are offered only
with their own files (OpenD2K's text no longer makes them appear without the folder / the disc). A saved choice of one of
them whose files are gone keeps the Russian text (`resolve` falls back to Русский, not English).

**Migration.** `ru-ai` is an alias of `ru` (`lang::fromCode`): settings.ini `language=ru-ai` (and the Advanced
`languageText` / `languageVoices` / `languageMovies`) is read as `ru` and saved as `ru` (`Settings::load`), and
`--language ru-ai` still works (stored as `ru`). A settings.ini written by 0.0.6 (`language=ru`) opened with 0.0.5 shows
English (0.0.5 does not know `ru`). Use `--language ru` from now on.

**The AI voices.** The speech of the AI set: **Russian voices created with AI, similar to the original**, an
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
- **Availability:** the voices are optional (0.0.6): without them Русский plays the English speech, no hint (the
  Original Language page names the folder and the download). Before 0.0.6 the entry was offered only with the voices.
- **Missing lines** (the Gruntmods `S01..S18` and new-unit voices, anything not generated) play the original
  English files, never the Stream dub or the PS1 disc. Silent files are skipped as for the Stream dub.
  SFX (`SOUND.RS`) stay the game's own.
- `--sound-test --language ru` lists each speech sample's file: with the full set, all 141 speech samples of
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

### Polski (Polish)

Before importing game data, choose **Polski** on the first screen. Once the game is installed,
choose **Polski** under Options → General → Language or start with `--language pl`.
For Polish text with different audio, select **PL** in the Text row or use `--text-language pl`.
Polish text comes with the game. Voices and cutscene speech are optional.
For Polish cutscenes, place the speech-only AUDs and their matching timing TSVs in
`Voices/pl-ai/Movies/`. Select Polski or `--movies-language pl`. The game plays the
installed English PC movies and lowers their soundtrack under the dialogue.
Missing tracks and other editions use their original sound. Use `--movies-language en`
to disable this overlay without changing the in-game voices.

**Polish AI voices**. Place the folders from the optional `pl-ai-voices` pack under
`Voices/pl-ai/` in your user data directory (`UserData` in a portable installation).
`GAMESFX/` holds 250 in-game lines and `Emperor/` holds 69 Emperor announcements and replies.
Leave the saboteur’s laugh to the game. The Emperor also supports bundled translations in
`campaigns/emperor/voice/pl/` when no Emperor files are in the pack.
Choose **Polski** for text and speech together, or **Voices → PL** (`--voices-language pl`) for
speech alone. Missing lines use the original audio. With no Polish voices installed the game
uses English. A release manifest can offer the optional pack with install kind `ai-voices-pl`.

- `assets/lang/pl/text_pl.tsv` supplies Polish labels, messages and original summaries for the player's
  `Text.UIB`. Keep the keys in order, including numbered occurrences, placeholders and `¬` line breaks.
- `src/render/ui_text_pl.inc` translates interface labels and help by their English keys. `formats_test`
  checks coverage. Use the terms in `assets/lang/pl/glossary.tsv`.
- `campaigns/emperor/E*V1.pl.ini` supplies the nine Emperor missions. Mission 6 also has a co-op briefing.
  The editor's **PL** tab saves Polish text to a separate `.pl.ini` beside the base mission.

Polish uses UTF-8. The bundled Play typeface covers Polish letters when a bitmap font needs a fallback.

### Nederlands (Dutch)
Code `nl` (`--language nl`, Options → General → Language → **Nederlands**). Added
2026-12-08 (owner; tester: X3M, Discord). OpenD2K overlays its Dutch text on the English Text.UIB by key. Dutch speech selects the Emperor’s Dutch
recordings and the optional Dutch pack for stock voices. Missing stock lines and cutscenes use English. The Advanced
Voices row can select Dutch independently of the text.

**Files** (in git, our own text, CC BY-NC-SA 4.0):
- `assets/lang/nl/text_nl.tsv`: exactly the keys of `text_uk.tsv`, in its order (`formats_test` checks the key list,
  leading spaces and that every value is CP1252). Interface-type strings of Text.UIB (buttons, short messages, score
  screen, ranks, unit and building names, credit roles) are translated; the campaign briefings (`*Text2` and the `IG_`
  copies) and the unit / building descriptions (`B_*`) are **OpenD2K's own short texts** (situation + objective;
  requirement, weapon or purpose, range, speed, armour), not translations of the original prose.
- `assets/lang/nl/glossary.tsv`: the Dutch term list. Spice = **specerij** everywhere (not the English "spice");
  Construction Yard = Bouwplaats, Refinery = Raffinaderij, Harvester = Oogstmachine, Starport = Ruimtehaven, Wind Trap
  = Windval; house, unit and faction names stay as in the game (Atreides, Harkonnen, Ordos, Sardaukar, Fremen). The
  interface says "je" to the player; mentats and officers in briefings and mission messages say "u".
- `campaigns/emperor/E?V1.nl.ini`: the Emperor campaign, "De Verborgen Hand" (`campaignSuffix` = `nl`).
- `src/render/ui_text_nl.inc`: the Enhanced / 3D interface and every option description, `{English, Dutch}` rows like
  `ui_text_uk.inc` (UTF-8). `formats_test` runs `render::coverageGaps("nl")`: every English label and description needs
  a Dutch row, no row may be stale or empty - **a new UI string needs its Dutch row too**. New rows can go at the end
  of the file (one section per area).

**Loading and packaging.** `lang::Sources::nlOwnText` = `platform::findOwnText("nl")`, as for Ukrainian:
`assets/lang/nl` is installed by `cmake --install` (Windows / Linux / Flatpak via `cmake/Desktop.cmake`), copied into
the macOS bundle, the iOS and tvOS apps, and carried by the Android APK as `lang/nl/text_nl.tsv` (copied to
`<pref>/lang/nl/`). The public export takes it with `assets/**` and `campaigns/**`.

**Fonts and encoding.** Dutch is CP1252 (`codepageOf`). The game's English bitmap fonts (Gruntmods `FONT.FNT` /
`FONTCOL.FNT` + `bin/FONT.BIN`, byte-identical to the French / German / Spanish ones) map the Latin-1 accents
(é 0x8D, ë 0x8F, ï 0x93, ...) to glyphs, so Graphics: Original and the original-style pages draw Dutch with no extra
font; `formats_test` checks that every character of `text_nl.tsv` has a glyph in `FONT.FNT` when the game data is
present. Enhanced / 3D draw with the Play font. Text printed into the original artwork (sidebar buttons in
`UI_ENG.R16`, title art) stays English.

**Dutch AI voices** (optional, owner approved 2026-12-08). The 250 spoken IDs in `tools/voice/nl_ai_voices.tsv`
cover the original announcers, territory map and unit replies. The saboteur’s laugh uses the player's original.
The `nl-ai-voices` extra uses install kind `ai-voices-nl`. A release manifest listing it adds a Dutch row under
Options → Art pack. For a local install, extract the pack and place its `GAMESFX` directory under `Voices/nl-ai/`,
then choose Nederlands under Options → Language.

To regenerate locally, use `tools/voice/uk_ai_refs.py --lang nl --no-vc` with the player's own English
`GAMESFX` as `--orig` and a private reference directory as `--out`. Pass those folders to
`uk_ai_voices.py --lang nl --engine firered --boot-rounds 2` with `--orig` and `--firered-refs`.
FireRedTTS3-Base (Apache-2.0) bootstraps each of the 15 speakers in Dutch. The generator matches timing and
level to each English line, adds procedural radio effects to the units and a comb filter to the Ordos.
For difficult lines, `refline=ID` gives FireRed one further Dutch reference round using a checked line
from the same character. The fifth TSV column records the reference, seed and any pronunciation spelling.
Some short replies were generated at the end of a Dutch sentence. Their `cut_ms` values remove the
introduction before timing, radio processing and the final Whisper check. For replies masked by the
radio effects, `drymix` and `radio_gain` preserve more of the clean voice and lift it above the squelch.
Check the encoded files with `uk_ai_check.py --lang nl --max-len 2.5` and local Whisper. The optional
`vc=1` fallback uses a Dutch Piper take and Seed-VC (GPL-3.0). The `nl_NL-mls_5809-low` voice uses
Multilingual LibriSpeech (CC BY 4.0). Version 0.0.6 uses FireRed for all 250 lines. The Dutch Piper voice
was absent from the offline model store. [MLS dataset and credits](https://www.openslr.org/94/)

Local Dutch Whisper checked all 250 encoded files. The median character error rate was 5%, the mean
was 8.5%, and 118 transcripts matched exactly after normalisation. All files passed the duration,
leading-silence, level, clipping and hallucination checks. The maximum duration ratio was 1.87.
Two short replies exceeded the 35% character-error threshold after retries and need a native ear:
the Atreides engineer’s “Begrepen” (`A_ECONF1`) and the Harkonnen trooper’s “Paraat” (`H_ISEL1`).

The local Piper 1.9.0 is GPL-3.0-or-later. Keep English references and generated comparison audio local.
[FireRedTTS3 model card](https://huggingface.co/FireRedTeam/FireRedTTS3) · [Piper](https://github.com/OHF-Voice/piper1-gpl)

| Piper voice (Dutch) | Dataset licence and release use |
| --- | --- |
| `nl_NL-mls-medium`, `nl_NL-mls_5809-low`, `nl_NL-mls_7432-low` | Multilingual LibriSpeech (MLS), CC BY 4.0. The proposed Piper fallback is single-speaker `mls_5809-low`. Credit MLS and check the exact voice card and any fine-tuning base before shipping. [MLS dataset](https://www.openslr.org/94/) |
| `nl_NL-pim-medium`, `nl_NL-ronnie-medium` (candidate IDs) | No local model cards to confirm these versions or either dataset licence. Exclude from release until verified. [Netherlands voice cards](https://huggingface.co/rhasspy/piper-voices/tree/main/nl/nl_NL) |
| `nl_BE-nathalie`, `nl_BE-rdh` (medium and x_low for each) | Dataset licences unverified offline for both speakers. Exclude from release until each has a confirmed permissive grant. [Belgian voice cards](https://huggingface.co/rhasspy/piper-voices/tree/main/nl/nl_BE) |

**Emperor campaign in Dutch.** The line lists are `tools/voice/emperor_announcer_nl.tsv` (47 events),
`emperor_unit_radio_nl.tsv` (12 replies) and `emperor_map_nl.tsv` (10 territories). Run
`emperor_announcer.py --lang nl`, repeat with `--map`, then run `emperor_unit_radio.py --lang nl --engine firered`.
Their FireRed references come from Piper’s Ukrainian mykyta (announcer and infantry) and German Thorsten (crew).
Both voice cards list CC0 datasets. The Ukrainian voice was trained from scratch. The Thorsten card identifies
US English Lessac High as its fine-tuning base. The territory maps share the announcer’s Dutch bootstrap. SoundBank reads the
finished files from `campaigns/emperor/voice/nl/`. Only these project-created campaign voices ship in the game.
Local Whisper checked all 69 encoded lines. Median character error was 0%, mean 5.9%, and all ten map lines
were at or below 10%. The longest line relative to its English counterpart was 2.48 times as long.

## Adding a language (for translators)

Ukrainian, Simplified Chinese and Dutch were translated by players. A translation has three parts; you only need to
do the first two, and you can start with the first.

**1. OpenD2K's own interface: menus, buttons and option descriptions (no game files needed).**
- Copy `src/render/ui_text_nl.inc` (Dutch, about 1,700 lines) to `src/render/ui_text_<code>.inc`, for example
  `ui_text_pt_br.inc` for Brazilian Portuguese. Each line is `{"English", "Dutch"},`: keep the English text on the left
  exactly as it is and replace the right side with your language. A line you leave out stays English.
- Keep `%s`, `%d` and similar placeholders, and `\n` line breaks, in the same order.
- Start a term list `assets/lang/<code>/glossary.tsv` like `assets/lang/nl/glossary.tsv` (English term, your term, a
  note), so the same word (Harvester, Spice, Sardaukar...) is translated the same way everywhere.

**2. The original game's text: unit and building names, mission briefings, messages.**
These come from the Dune 2000 data you own (`Text.UIB`), and its English text is copyrighted, so we can't put it in
the repository. OpenD2K replaces it with `assets/lang/<code>/text_<code>.tsv`: one `key<TAB>translation` per line, see
`assets/lang/nl/text_nl.tsv` for the keys and its header for the format. A key you leave out stays English. Open an
issue for this part and we'll work out with you how to see the English lines in your own copy.

**3. Registering the language (we do this).** One entry in `src/formats/language.cpp`, the new table in
`src/render/ui_text.cpp`, the build files, tests and a font check (Latin, Cyrillic and Chinese letters are already
covered). Then we make a test build so you can check your text in the game.

**How to send it:** open an issue on https://github.com/OpenD2K/opend2k first, so two people don't translate the
same language at once, then send the files as a pull request or attach them to the issue. You're credited in
CONTRIBUTORS.md and the changelog. AI voices for a language are a separate, optional pack that we can make later.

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

### Russian repacks
Some Russian repacks replace the data folder's English `UI_DATA/Text.UIB` with a Russian one in CP1251, sometimes with
Cyrillic fonts (Fargus-style `FONT.FNT` / `FONTCOL.FNT` / `bin/FONT.BIN`). Read as CP1252 that text was mojibake
("Çàãðóçèòü" for Загрузить) on the original pages, whatever language was chosen (owner 2026-12-10, a Russian player's
video).
- **Detection** (`platform/language.cpp` detectStock, cached per file): `lang::isStockTextRussian` (the stock table's
  values are mostly CP1251 Cyrillic, `detectCodepage == 1251`) and `lang::fontMapCyrillic` (the stock FONT.BIN gives each
  of 0xC0..0xFF a glyph of its own, as the Fargus map does; the Latin map leaves blanks). Stored in
  `Sources::stockTextCodepage` / `stockFontsCyrillic`; the log says "Russian repack: ...".
- **Display:** the stock Text.UIB is always decoded from its own code page (`loadGameText`, also the English table under
  OpenD2K's own texts and the skirmish map names). With English chosen there is no English text left, so `resolve` makes
  the text CP1251 and draws it with the repack's Cyrillic fonts when they have them, else with OpenD2K's own glyphs. A
  Latin language over it recodes the untranslated values (transliterated), Russian uses the repack's Cyrillic fonts when
  no translation folder has them. Mission .ini texts and the other community files were already detected per file.
- **OpenD2K's own UI text:** Russian too while the player never picked a language (`lang::uiLanguageFor`,
  settings.ini `languageChosen`, set by every language pick and by a saved language other than English); a saved pick
  (English included) is kept.
- **Prompt:** at the main menu (both graphics modes; our modern box over the original page, like the other notices)
  "Your game's Russian translation is not the original..." in Russian, with the UI language's line under it when that is
  not Russian. *Download and switch to Russian* downloads the `ru-ai-voices` extra through the art pack downloader (the
  progress, Cancel and errors with Retry in the box) and then selects Русский (`ru`, OpenD2K's text + the AI voices);
  with the voices already there the button is *Switch to Russian*. *Not now* closes it for this run; with *Don't show
  again* the data folder goes to settings.ini `ruRepackDismissed` ('|'-separated). Not shown when Russian is chosen,
  before the first-run welcome page, or in one-frame runs. Screenshots: `--menu-page ru-repack`,
  `ru-repack-downloading`, `ru-repack-installed`.

## Non-English CDs
A French, German or Spanish retail CD (and its import, docs/STATUS.md) has the plain file names of the English one:
`UI_DATA/Text.UIB` in its own language (CP1252), `FONT.FNT` / `FONTCOL.FNT` / `bin/FONT.BIN`, `GAMESFX/` with its own
speech, plus `ui_<FRE|GER|SPA>.r16` next to `UI_ENG.R16` and `*_<F|G|S>.VQA` cutscenes. Before 0.0.7 only the Gruntmods
names (`TextFre.UIB`, `GAMESFXFre/`) made French / German / Spanish available, so such a CD ran as "English" (GitHub
#101, willow3100: the French CD v1.02, whose `GAMESFX` AUDs are the same files as Gruntmods' `GAMESFXFre`).
- **Detection** (`lang::stockLanguage`, run by `platform/language.cpp` detectStock with the repack check, cached per
  file): the stock Text.UIB's language is its `Language` value (ENG / FRE / GER / SPA; the key the original
  `Setup__LoadUI_LanguageFile` 0x460ec0 builds `ui_%s.r16` from), and only without a known value the common-word vote
  `lang::textLanguageByWords` (each language's short function words, e.g. the/and/you, le/les/des/vous,
  der/und/das/nicht, el/los/del/para; the winner needs 30 hits and twice any other's count). A CP1251 (Russian) table is
  never a Latin CD. The result counts only when the data folder also has that language's `ui_<LNG>.r16`. Stored in
  `Sources::stockLanguage`; the log says "Stock language: the data folder is the French CD (Text.UIB Language=FRE,
  ui_FRE.r16)". The Gruntmods data and the US CD say `Language=ENG`: unchanged.
- **The language:** available with the plain files (text = the stock Text.UIB with its own fonts, voices = `GAMESFX/`,
  sidebar art = `ui_<LNG>.r16`, cutscene letter f / g / s, OpenD2K's own labels and localized campaign texts in that
  language). It is the language in effect while the player has not chosen one (`platform::languageCode`: settings.ini
  `languageChosen`), so a fresh install of a French CD starts in French; the language lists mark it as selected.
- **English on such a CD** stays offered (hint "the game data is the French CD: its text and voices stay French"):
  there is no English text or speech, so only the sidebar art, the cutscene letter and OpenD2K's labels change.
- Only the French CD was tested (formats_test checks it when the import is present; `D2K_TEST_FRENCH_CD=<data dir>`);
  German and Spanish follow the same rule and are covered by synthetic folders.

## Settings and UI
`settings.ini`: `language=en|fr|de|es|ru|ru-ps1|ru-pc|uk|zh-CN|nl|pl` (`ru-ai` and `ua` are read as `ru` / `uk`), the Advanced overrides
`languageText` / `languageVoices` / `languageMovies` (empty = follow `language`), `translationDir`,
`aiVoicesDir` (empty = `<pref path>/Voices/ru-ai`) and `russianText=fargus|fixes|opend2k`.
- **Options → General** in both styles offers a *Language* row for every language with at least one part available. Below
  it, the Advanced rows *Text | Voices* and *Cutscenes*, plus a hint when the pick lacks something
  ("needs the Russian PS1 disc image").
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
