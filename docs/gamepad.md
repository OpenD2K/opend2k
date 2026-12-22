# Gamepad and TV remote

OpenD2K can be played start to finish with a gamepad (Xbox, PlayStation, Switch Pro, Steam Deck, most others SDL
knows) or a TV remote, menus included. Requested by edemirkan (GitHub #35). It follows the 1998 PlayStation version's
controls where they still fit.

Plug in a controller (or pair it) at any time. The last device you touch wins: press a button or push a stick and the
gamepad takes over (the mouse pointer hides, the sidebar turns half transparent like on the PS1); move the mouse or
click and everything is as before. Keyboard, mouse and touch keep working exactly as without a gamepad.

The button names below are the Xbox ones; the on-screen hints use your controller's own symbols (PlayStation cross /
circle / square / triangle, Nintendo letters).

## In battle (map)

| Button | Action |
|---|---|
| Left stick | the cursor (it speeds up the longer you push, slows down over units and buildings); pushing at the edge of the battlefield scrolls |
| Right stick | scroll the map (hold L3: twice as fast) |
| LT / RT | zoom out / in (Enhanced and 3D graphics) |
| A | click: select, order (move / attack / dock / repair), place a building |
| A held + move | selection box (*Box select harvesters* Off: harvesters / MCVs left out when other units are in it) |
| A twice on a unit | every unit of that type on the screen |
| B | cancel: placement, attack-move, repair / sell mode, force fire / move - otherwise deselect |
| X | cursor mode: normal -> repair -> sell -> normal |
| Y | the build panel (below) |
| LB held | the command ring (below) |
| RB held | the build ring (below) |
| D-pad up / right / down / left | control groups 1-4: tap = select (tap again = centre the view on it), hold half a second = make the selection that group |
| Start | the in-game menu; hold 0.6 s = tactical pause (when Options -> Tactical pause is on) |
| Back / View | the sidebar solid / half transparent |
| R3 | one more of the last thing you built (+1) |

The A button works the same whatever Options -> Mouse controls says: it selects and orders like the original's left
click; B deselects.

## Command ring (LB)

Hold LB, point the right stick (or the left stick / D-pad) at a slice, let go:
Guard, Scatter, Attack-move, Stop, Deploy, Force fire, Force move, Repeat build. Attack-move, Force fire and Force move
then wait for your next A on the map (B cancels). With nothing selected you can repeat a build and use any available repair or team actions.
With exactly one own factory selected and no units (*Factory rally points* on) the Attack-move slice reads **Rally
point**: the next A on the ground sets that factory's rally point, A on the factory itself clears it (B cancels;
"Rally point" shows next to the cursor while armed). Attack-move was already on the ring; the rally point was new in
0.0.6 (foxtrot2novmbr, ModDB).

In a skirmish with a Modern computer ally, hold the command ring and press **Confirm** at the cursor
(default LB + A). With a human ally too, confirm the centre of the ping wheel. Choose an [ally order](ally-orders.md)
with the D-pad and Confirm. Go up from the first row to switch computer allies. Cancel closes the panel.

## Build ring (RB)

Owner idea (2026-12-06). Hold RB (R1 on a PlayStation pad; L3 in the PS1-style preset, where R1 is the slow cursor): what the sidebar can build appears around the middle of
the battlefield, drawn like the command ring (Graphics: Original: the original sidebar icons and colours). The game
keeps running; let go of RB to close it (production goes on).

- **Pages**: it opens on **Units** (the Infantry and Vehicles tabs); D-pad down / up = the next / previous page:
  Buildings, Special (palace weapons and building upgrades) and Starport (while you have a working starport). Pages
  with nothing to build are skipped. More than 8 items: D-pad right / left shows the next / previous 8 ("1/2").
- **Slots**: the same items, prerequisites and order as the sidebar's tab, with its icon, price, queue count (or the
  infinity mark) and the build progress as the clock wedge; greyed exactly when the sidebar greys them. The middle
  shows the page, the pointed item's name and price (red when your credits do not cover it). Graphics: Original shows
  the price under each icon (the original icons have none).
- **Point** with the left or right stick (whichever is pushed further); the slot stays picked when you let go of the
  stick.

| Button | Units | Buildings | Special | Starport |
|---|---|---|---|---|
| A | +1 (held: more after half a second) / Original queue: build / resume | build; on a READY building: place it | upgrade / launch a charged palace weapon | pick |
| X | one fewer (Extended queue) / hold, again = cancel (Original queue) | hold, again = cancel | hold / cancel the upgrade | unpick |
| Y | build forever / stop (Extended queue) | - | - | Purchase |
| RB released | close | close; on a READY building: place it | close | close |
| B | close without doing anything | same | same | same |

Placing works as from the build panel: the footprint is on the cursor in the middle of the battlefield, A places it, B
cancels. A palace weapon that needs a target (air strike, Death Hand) waits for your A on the map the same way.
Every action is the sidebar's own click on that item (the same rules and orders as with the mouse), so the ring
changes nothing in the simulation, save games or multiplayer.

### Field orders

On desktop with Enhanced 2D or 3D, set **Graphics → Sidebar** to **Field orders**.
With the default bindings, hold RB to open the selected producer's orders. With no
producer selected, the ring starts on Units as usual.

- Tap LT or RT while holding RB to step between your buildings. The amber corners
  and radar marker show which one. The camera and the selection stay put. Two
  factories of the same type are numbered from north to south, then west to east.
- With Independent queues, A sends the order to that factory. With Shared queues,
  the ring shows which factory is primary. Press R3 in a different factory's ring to
  make it primary. R3 on the battlefield still repeats the last order.
- D-pad up or down returns to the general pages. Special includes the palace
  powers and airstrike. Starport shows the basket count and value after a pick.
- Release RB to return to the map. A ready building under the cursor follows
  the usual placement rule. B closes the ring without placing.
- Y on the battlefield opens the complete panel, including all four tabs. Close
  it with B to get the space back.

A custom trigger binding takes precedence over changing buildings. The command
ring and map zoom keep their existing controls.

## Descriptions in menus

With a gamepad the option descriptions follow the focused row and appear only while you hold the top face button (Y /
Triangle); a small hint at the bottom right ("Y Hold: description") shows when the focused row has one. Controllers
without that button (the Siri Remote) show the focused row's description as a short line at the bottom instead. With a
mouse the descriptions still appear on hover (owner 2026-12-06: the hover panel covered the page on a TV).

## Build panel (Y)

The panel (the Enhanced sidebar, or the original sidebar in Graphics: Original) becomes solid and a highlight replaces
the cursor. The game keeps running.

| Button | Extended production queue | Original queue |
|---|---|---|
| D-pad / left stick | move the highlight (radar, buttons, tabs, icons; at the end of a list it scrolls) | same |
| A | +1 | build / resume |
| A held | keeps adding, faster after half a second | - |
| X | one fewer | hold, again = cancel |
| RB + A | build forever / stop building forever | - |
| LB / RB | previous / next tab (Original: the building / unit strip) | same |
| B or Y | close the panel (production keeps going) | same |

A on a finished building starts placing it and returns to the map with the footprint on the cursor: A places it, B
cancels. Repair, sell, upgrade, starport and palace buttons work as their clicks. On the radar, A centres the view
there and the left stick moves the view at the map's scale (full tilt crosses the whole map in about 2 seconds).

## Menus

D-pad = the arrow keys (move the highlight, change a value), A = Enter, B or Start = back / Esc, LB / RB = previous /
next page (Options tabs). The left stick shows a cursor: A then clicks where it points (for the original-style menus,
the campaign map and briefings). Text fields use the system's on-screen keyboard where there is one (Android, iOS,
Steam Deck); every name has a default, so nothing needs typing.

## Split screen (two players)

Skirmish > Players > *Split screen*, or Multiplayer > *Split screen* (docs/split-screen.md has the details).

- **Who gets which gamepad:** with one gamepad on a computer, player 1 has the mouse and keyboard and player 2 the gamepad. With two
  gamepads the one that was connected first is player 1's (left or top half); the mouse and keyboard stay with player 1 too.
  On a TV both players need a gamepad; a TV remote does not count as one.
- **Swap gamepads** in the lobby or in the pause menu exchanges them until the game ends.
- All buttons work as in this document, for both players at the same time, each in their own half. Both use the same bindings.
- **A lost gamepad** stops the game for both. Connect it again, or press a button on another gamepad. On a computer player 1
  can also click or press a key to go on with the mouse and keyboard.
- **Pause:** Start opens the menu in your half and stops the game for both; Start on the other gamepad closes it again, except out of
  Options. Start held is the tactical pause, when that rule is on. The game also pauses when its window loses the focus.

## Rebinding

Options -> Controls -> Key bindings has a **Gamepad** column next to the two keys of every action, and a Gamepad section
with the gamepad-only actions (select, cancel, cursor mode, panel, ring, build ring, precision, zoom, sidebar toggle,
repeat build, fast scroll). Click a Gamepad cell, then press the button (hold a shoulder button first for a combination). Presets:

- **Default**: the tables above (no precision cursor: the analog stick is slow when pushed a little and the cursor
  slows over units and buildings; owner 2026-12-06).
- **PS1-style**: as the 1998 PlayStation version - L1 + A / X / Y / B select teams 1-4 (hold to assign), R2 scatter,
  L2 guard, Select opens the ring, R1 held = the slow cursor, L3 held = the build ring, the D-pad moves the cursor. No
  zoom on the triggers and no fast scroll (the PS1 had neither).

Buttons used twice are marked red. Saved in settings.ini (`pad.preset`, `pad.<action>`).

## TV mode and remotes

Options -> Controls -> Key bindings -> TV mode: **Auto** (on for Android TV, and in fullscreen wider than 1600 pixels
while a gamepad is in use), Off, On. TV mode makes the cursor larger and the button hints bigger. The Steam Deck gets a
larger cursor at the normal size.

Air-mouse remotes (Android TV) are a mouse for the game. Hold OK half a second without moving to open the command ring
(point at a slice, let go); a short press is a normal click. The remote's Back button first cancels / deselects in a
game, and opens the in-game menu only when there is nothing to cancel; its arrow keys scroll the map (the arrow-key
bindings). The app shows up on the Android TV home screen with its own banner.

## For testers

`d2k --map A1V1.MAP --frames 40 --gamepad-script FILE --screenshot out.bmp` drives a virtual gamepad: lines
`<frame> <input> <value>`, inputs by the settings.ini names (`A B X Y LB RB Start Back L3 R3 Up Down Left Right`), axes
`leftx lefty rightx righty` (-1..1) and `lt rt` (0..1). `--pad-preset default|ps1` picks the layout for the run.
`D2K_PAD_LOG=1` logs every button (and the build ring's pages and clicks). `--gamepad-script` may be given
again for a second gamepad (the first script is the one connected first). `<frame> unplug 1` takes the script's gamepad
away, `<frame> plug 1` connects it again with a new id, as a real one.
