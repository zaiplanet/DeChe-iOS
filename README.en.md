# Đế Chế 1 (Age of Empires for iOS)

[Tiếng Việt](README.md) · **English**

## Port updates (zaiplanet)

This fork continues [iOSVNNews/DeChe-iOS](https://github.com/iOSVNNews/DeChe-iOS). It focuses on strategy-game touch controls for phones and a leaner interface.

### Touch controls
- **Single tap:** select a unit, or give the selected group an order (move, gather, attack).
- **Switch selection with one tap:** with villagers or soldiers selected, tapping another of your own buildings or units selects it straight away. There is no need to press Deselect first. The exceptions are deliberate orders: tapping a building under construction (help build), a farm (go farm), a transport boat (board), a wounded unit while priests are selected (heal), or a dock while a trade boat is selected (trade).
- **Double tap a soldier or villager:** select every unit of that type on screen.
- **Drag from a selected unit:** put a finger on a selected unit and drag to the target. A dashed arrow shows the direction, and the target ring changes colour by order: green to move, yellow to gather, red to attack. Lift to give the order; lift over the HUD to cancel.
- **Hold two fingers still for about 0.2 s:** a selection box appears, with the two fingers as opposite corners.
- **Quick two-finger tap:** deselect everything.
- **Swipeable build menu:** every building sits on one row of cards. Swipe left/right to browse; a quick flick keeps the row gliding and slowing down. Arrows at the edges show when buildings are hidden. **More ›** slides to the next 4 buildings. There is no "More buildings" paging any more. Tap a card to choose it, or drag it onto the map to place it as before.
- **Two-finger drag:** pan the map; pinch to zoom.
- **Minimap matches the map:** the minimap is now a diamond rotated like the main view, as on PC. Drag the map up and the white frame on the minimap goes up too. Before, the minimap was flipped and the frame moved the wrong way.
- **Closer zoom:** maximum zoom goes from 1.3× to 2.2×, so buildings and units are big enough to see and tap on a phone. The HUD keeps its size while zooming.

### Order feedback
- A move order shows a shrinking target ring with the PC's "move to" animation where you tapped.
- A gather or attack order makes the target's own footprint blink 3 times in yellow or red, like the PC's target blink, instead of the large circle used before.

### Rally flags
- Select a town center, barracks, archery range, stable, temple, academy, siege workshop or dock, then tap an empty spot to plant a flag.
- Units trained there walk to the flag.
- Planting the flag on a tree, mine or berry bush with the town center selected sends new villagers straight to gather it.
- While the building is selected, the flag shows on the map (player colour, animated) with a dashed line from the building.

### In-game interface
- The resource bar is thinner, about 7% of the screen height. Wood, food, gold and stone use the PC menu-bar icons instead of words.
- With nothing selected, the bottom bar disappears. Only a small minimap in the left corner and 5 shortcuts on the right remain (Idle villagers, Box select, Select army, Town Center, Barracks), so the map fills almost the whole screen.
- Selecting a unit or building brings up a lower command bar.
- The HUD, overview map and menu panels use the stone texture from the PC dialogs instead of a flat colour.

### Maps
- **Opponents on "PC terrain" maps:** these maps come from PC campaign scenarios and have many islands and lakes. Bases used to be placed on fixed tiles, so an AI could end up on another island with no land route. Now every base is placed on the largest landmass, far apart and always reachable on foot, even on the small 48×48 map.
- **First-install map fix:** the default setting pointed past the end of the PC map list, so the first match opened the wrong map. The default is now "Siege In Canaan" (96×96, little water).
- **Revealed map, no fog:** new matches show the whole map with no overlay by default, so terrain and opponents are easy to see. Turn them back on in **New game → Rules & starting ages** (Fog of war / Reveal map).

### Sound
- Work, combat, training and collapse sounds are now positional: full volume on screen, fading past the edge and silent more than half a screen away. They also pan left or right by position. Before, every sound on the map played at the same volume.
- **The PC's full sound set**, taken from the sound table in `empires.dat` (Rise of Rome). Before, every building used the barracks sound and every soldier spoke with a villager's voice.
  - **On select:** each building and unit type has its own sound: houses, storage, market, temple, towers, wonder, infantry, cavalry, elephants, camels, siege and boats.
  - **On order:** villagers answer according to the job (chop, mine, forage, hunt, farm, build, repair). Soldiers use their own type's acknowledge and move sounds. Placing a foundation plays the builder sound.
  - **Combat and work:** swords, bows, slings, catapults, ballistae, elephants, lions, alligators, fire galleys; hammers, axes, picks, foraging, farming and hunting. They play when the blow lands.
  - **On death:** horses, elephants, camels, chariots, sinking boats, broken siege, collapsing buildings.
  - **Alerts:** your unit trained, building finished, research done, age advanced, farm exhausted, and the under-attack warning (at most every 20 s, as on PC).
- **Terrain ambience**, like the PC's `handle_terrain_sound`: every 20 seconds the most common terrain on screen (grass, water, desert or forest) plays a 6-second clip of wind, birds, waves or forest that fades out. In-game music plays as before.
- Sounds are decoded the first time they play, so the app uses little extra RAM.

### Settings
- New **Settings → Display & Audio → In-game HUD text size (shown as “Cỡ chữ HUD trong trận”)**, 5 steps from 85% to 145%. The choice is saved.
- **Sharp pixels (even scaling)**, on by default in **Settings → Display & Audio**. The PC art is magnified by an uneven factor (about 1.6–2.6×), so some art pixels used to be wider than their neighbours, and edges were jagged and shimmered while panning. Now every original pixel covers an even block and only the boundary between two pixels is blended; the silhouettes of units and buildings and the edges of terrain tiles stay the same. Text is unaffected. Turn it off to get the old drawing back.

### Smoother play
- Units are drawn at a position interpolated between two simulation steps. The simulation runs 30 times a second while the screen refreshes 60–120 times, so units no longer jump step by step when moving.
- **No more hitch every second with many AIs:** all computer players used to "think" on the same step, each taking about 6–10 ms, so with 7 AIs that step took 46–69 ms. Now each AI thinks on its own step within the second; research and ages are still settled exactly once a second. The slowest simulation step dropped to about 9–12 ms.
- **The screen no longer waits for the simulation:** the HUD, fog and age-based building art used to ask the match host every frame and had to wait while a simulation step was running. Now, during a step, the screen uses the latest snapshot instead of waiting. In a test with about 1,900 units, the longest fog stall dropped from 18–21 ms to 0.2 ms and the longest HUD stall from 82 ms to 2.6 ms.

### Install and identity
- The game always runs in landscape, including the launch screen.
- The bundle ID is now `com.zaiplanet.deche`. iOS treats it as a separate app: it installs side by side with the iOSVN build but does not share saves. To bring an old match over, export a `.deche` file from the old app and import it here.

### Version history
| Version | Date | Main changes |
|---|---|---|
| **1.3.6** | 2026-12-18 | **Sharp pixels (even scaling)** mode, on by default, can be turned off in Settings. No more once-a-second hitch with many AIs: each AI thinks on its own step, and the slowest simulation step dropped from 46–69 ms to 9–12 ms. The screen no longer waits for the simulation: the longest fog stall dropped from 18–21 ms to 0.2 ms, the HUD's from 82 ms to 2.6 ms. The smoke test checks that a tap switches the selection without deselecting first. |
| **1.3.5** | 2026-12-17 | The PC's full sound set (select, order, combat, death, alerts) and terrain ambience every 20 seconds, as on PC. |
| **1.3.4** | 2026-12-17 | Swipeable build menu instead of the "More buildings" button. |
| **1.3.3** | 2026-12-17 | Minimap rotated the same way as the main map. |
| **1.3.2** | 2026-12-17 | Sounds fade with distance and pan left/right by position. PC-style target blink. Forced rotation removed. |
| **1.3.1** | 2026-12-17 | Always landscape from launch. |
| **1.3** | 2026-12-17 | Version number under the icon. Closer zoom (up to 2.2×). Bases on "PC terrain" maps are always reachable on foot. Map revealed by default. |
| Before 1.3 | 2026-12-16 | RTS-style touch controls, order feedback, rally flags, compact PC-styled HUD. |

#### Screenshots of 1.3.6 (iPhone 16, landscape, in the simulator)

**Switch selection with one tap.** With a villager selected, tapping the town center selects it (white outline; the bottom bar shows Train villager, Advance to Age 2 and the queue). Tapping the villager again brings back the villager's commands. Deselect is never pressed.

![Three steps of switching selection: villager, town center, villager again](docs/screenshots/v1.3.6-selection-switch.jpg)

**Sharp pixels (even scaling).** The same scene, captured 2 frames apart and enlarged 3× for clarity. On the left (old drawing) some pixels are wider than others and edges are jagged; on the right every original pixel is even and the edges are smoother without blurring.

![Sharp pixels off and on around the town center](docs/screenshots/v1.3.6-sharp-pixels.jpg)

The toggle is in **Settings → Display & Audio** (the screenshot shows the Vietnamese interface):

![Display & Audio settings with the Sharp pixels toggle](docs/screenshots/v1.3.6-settings.jpg)

---

Đế Chế Rebuild 1 is Age of Empires for iPhone and iPad, with touch controls and up to 7 computer opponents. You can also host a LAN room with friends. This is a fan project, not an official Microsoft release.

**[Download Đế Chế Rebuild 1](https://github.com/iOSVNNews/DeChe-iOS/releases/latest/download/DeChe-Rebuild-1.ipa)** · [All releases](https://github.com/iOSVNNews/DeChe-iOS/releases) · [Report a bug](https://github.com/iOSVNNews/DeChe-iOS/issues)

![A Yamato base by the river on the Birth of Rome map](docs/screenshots/rome-wide.png)

## Installing

The game runs in landscape on iPhone and iPad from iOS 15. Download `DeChe-Rebuild-1.ipa` from the **Assets** of the latest release. Sign the IPA with your own personal certificate before installing; on first launch, wait while the game unpacks its data.

- **Free:** use [Sideloadly](https://sideloadly.io/) on Windows or macOS, connect the iPhone, pick the IPA and sign it with your personal Apple ID. To manage apps on the iPhone itself, use AltStore Classic: install AltServer on [Windows](https://faq.altstore.io/altstore-classic/how-to-install-altstore-windows) or [macOS](https://faq.altstore.io/altstore-classic/how-to-install-altstore-macos), then import the IPA from **My Apps → +**.
- **Paid personal developer account:** enrol in the [Apple Developer Program](https://developer.apple.com/help/account/membership/program-enrollment). Ad Hoc signing needs a distribution certificate and a [provisioning profile containing the device UDID](https://developer.apple.com/help/account/provisioning-profiles/create-an-ad-hoc-provisioning-profile/). This is optional if you only want to try the game. Never send your Apple ID password or signing keys to certificate sellers.
- If the iPhone asks, turn on [Developer Mode](https://developer.apple.com/documentation/xcode/enabling-developer-mode-on-a-device) in **Settings → Privacy & Security**.

If you are upgrading, **back up your saved matches first**. This build recognises the two different offline save formats of v1.0.80 and v1.0.92. Opening a match does not overwrite the old file. If you can, keep saving to an empty slot. Do not delete the old app before keeping a copy.

## Playing

- **Single player:** tap **New game → Map & players** to choose the map, civilization, number of opponents and difficulty, then **Start match**. For an 8-player match like the screenshot, choose **Birth of Rome** with **7 opponents**.
- **Campaign:** new matches use the PC scenario's factions and alliances, not the single-player opponent count. If an old save is already missing factions, restart that scenario; updates do not add factions to a match in progress.
- **Starting age:** in **New game → Rules & starting ages**, choose age I–IV separately for yourself and for the AI opponents. Both start in age I by default. Technologies still need research. Campaigns, online rooms and saved matches keep their own ages.
- **Maps and teams:** choose **Random** for new terrain and start positions every match. With 3 opponents, choose **Teams → Custom** and set **1, 1, 2, 2** for 2 vs 2. There are 10 Random styles and sizes from 72 to 250 tiles per side.
- **Language:** open **Settings → Language** (Cài đặt → Ngôn ngữ). The interface switches immediately and remembers the choice. Some Portuguese and Indonesian lines are still in English. Map names, campaign text and player messages keep their original wording.
- **Playing with friends:** one device hosts a room and the others join it on the same Wi-Fi. If the room does not show up, enter the host's local IP and port. A remote server address also works if that server has been set up; this repository does not run a shared server.
- **Import an offline match:** open **Continue match → Import .deche**, even when all 12 slots are empty. In the Files app pick an offline save (up to 16 MB), then choose the target slot. If the slot is in use, check the slot number and confirm **Overwrite**. **Cancel import** changes nothing. The source file is not moved. Online saves are not supported.
- **Delete an offline match:** in **Continue match**, choose **Delete** next to the slot, check the slot number and confirm **Delete**. This cannot be undone.
- **Save a match:** in a match, choose **Menu → Save match** and pick one of 12 slots. Tap again to confirm overwriting. To carry on offline, tap **Continue match** on the home screen and pick the slot. Online saves live only on the room host and are reopened from the room screen. Offline saves are separate. Cheats are offline only.

[Controls, building and farming guide (Vietnamese)](docs/GAMEPLAY.md)

## If something goes wrong

To capture a bug, repeat the action that failed. If the game quits, reopen it and choose **Settings → About → Export log**. Open **Files → On My iPhone/iPad → Đế Chế Rebuild 1 → DeChe-diagnostics.txt**. Each export replaces the previous report. The game keeps up to the last 128 events, including before a restart, with UTC time, platform, build, mode, slot number and event code. No names, chat, addresses or match contents are recorded. Nothing is sent automatically. Attach this file only if you want to, not the raw `log.txt`.

Open a [GitHub issue](https://github.com/iOSVNNews/DeChe-iOS/issues) with the game version, device model, iOS version, the steps that trigger the bug and whether you were playing offline or online. For save/load bugs, also give the map, number of players and the version that created the save. Screenshots or a short video help a lot.

The game has all 64 PC terrains, but the victory conditions of some campaign scenarios and some technology rules do not yet fully match the original.

## Source code and credits

The iOS source code is licensed under [GPLv3 or later](LICENSE). Folkert van Verseveld's [aoe](https://github.com/folkertvanverseveld/aoe) engine keeps its Apache 2.0 licence; the PC data reader is based on [decheonline](https://github.com/ericsnguyen9941/decheonline). Music is rendered with [FluidSynth](https://www.fluidsynth.org/) and the FluidR3 GM sound font. Age of Empires, Rise of Rome and the original assets belong to Microsoft and Ensemble Studios; the source licence does not cover those assets.

[Build and test (Vietnamese)](docs/BUILD.md) · [PC data comparison](docs/DATA-SOURCES.md) · [Component licences](NOTICE.md)
