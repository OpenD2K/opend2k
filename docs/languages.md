# Languages

One setting picks the game language: **English / Français / Deutsch / Español / Русский (PS1) /
Русский (перевод) / Русский (AI, оригинальные голоса) / 简体中文**. It switches text, fonts, the sidebar art, speech and cutscenes together. An
optional *Advanced* mix picks the Text, Voices and Cutscenes languages independently. The player's game
data supplies the original assets. OpenD2K also provides its own Chinese and Russian text and optional
Russian voices.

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
the TrueType and original bitmap interfaces. These files are included in desktop, iOS and Android packages.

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
file names). `SoundBank` takes the Russian file first when the resolved speech language is one of the Russian ones
(`lang::isRussian(activeLanguage().sel.voices)`: Русский (перевод), Русский (AI), Русский (PS1), also through the
Advanced voices override), file by file, so a missing Russian line stays English. French / German / Spanish speech
hears the English Emperor.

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

**Loading.** `lang::Sources::ruOwnText` = `platform::findOwnRuText`: `<ru-ai voice folder>/text_ru.tsv` (the ru-ai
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
- Graphics: Original draws everything with the game's bitmap fonts, and only the Fargus fonts have Cyrillic glyphs.
  Without them `resolve()` gives English text when the language is applied in Graphics: Original
  (`Selection::bitmapFontsOnly`; `languageKey` changes with the graphics setting only for a Russian text language, so
  switching the look in the front end reloads the texts). With the Fargus folder present OpenD2K's text uses the
  Fargus fonts and shows in Original too. A battle keeps its text when the look is switched in the battle: CP1251 text
  drawn with a non-Cyrillic bitmap font is then transliterated to Latin letters (`render/text.cpp`,
  `lang::bitmapFontsCyrillic`), never shown as Latin-1 accents. Our own Cyrillic bitmap font is a later step.
- The classic unit and building cards in the picture-book briefing still use bitmap fonts in Enhanced and 3D.
  With OpenD2K Russian text and no Cyrillic bitmap fonts, these cards display Russian in Latin transliteration.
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
  pack". With the voices but no translation folder the text is OpenD2K's own `text_ru.tsv` (Enhanced / 3D; English in
  Graphics: Original), or English when no `text_ru.tsv` is found.
- **Missing lines** (the Gruntmods `S01..S18` and new-unit voices, anything not generated) play the original
  English files, never the Stream dub or the PS1 disc. Silent files are skipped as for the Stream dub.
  SFX (`SOUND.RS`) stay the game's own.
- `--sound-test --language ru-ai` lists each speech sample's file: with the full set, all 141 speech samples of
  samples.uib come from the ru-ai folder, 54 SFX from SOUND.RS (7 are missing in the game data itself).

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
`settings.ini`: `language=en|fr|de|es|ru-ps1|ru-pc|ru-ai|zh-CN`, the Advanced overrides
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
- Original pages need Cyrillic bitmap fonts to display Russian OpenD2K controls.
- Fargus without the text fixes leaves the 96 Gruntmods-only keys in English.
- OpenD2K's Russian text still uses the Fargus fonts for Cyrillic in Graphics: Original. The mode falls back to
  English when those fonts are unavailable.
- The Stream dub's `*_MAP*` and `*_PRMRY` files are silent placeholders, so Russian (PS1) plays silence for
  the campaign-map lines (docs/russian-translation-review.md, open points).
- French, German and Spanish cutscenes need the Gruntmods cutscene installer for that language (data
  page → *Choose installer*). Until then the English movies play.
- Russian (PS1) has one voice set for all houses (the disc's Harkonnen/Ordos banks copy Atreides). The
  Ordos saboteur lines and the `*_MAP*` briefing lines come from the Stream dub (or English).
