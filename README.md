# MS Saga Native

Experimental, unofficial Windows x64 port of *MS Saga: A New Dawn*. The assisted replay reaches story stage 269, including the four fortresses, the Underground Hangar, the Altron Gundam battle and the following save station. It uses scripted positioning and supplied items. The next story events and the ending remain unfinished. Continuous play from a new save and full PS2 parity remain unverified.

## Garage customization

The garage supports part and equipment swaps, tuning, pilot reassignment and suit storage. Builds retain both weapon hands and integrated weapon order across saves. Pilot exchanges carry that order with the suit. Retrieving a stored suit rebuilds its integrated weapons in the game's default order.

The garage also supports paint, suit renaming and automatic parts setup. Some engineer menu behavior still differs from the PS2 version. Back up saves before switching between executable versions. Older executables can reject a suit saved with left-first integrated weapon order.

## Play on Windows 10 or 11 (x64)

1. [Download the portable ZIP](https://github.com/Spamroach/MSSagaNative/releases/latest/download/MSSagaNative-Windows-x64.zip) and unzip it into its own writable folder. The GitHub source archives are for developers.
2. Extract your own unmodified US PlayStation 2 ISO (SLUS-21270) into the included `disc_extracted` folder. Only `SLUS_212.70` and `AFSLIST0.AFS` are required. They should sit directly inside that folder. If already extracted elsewhere, use Browse in the launcher.
3. Run **MSSagaLauncher.exe** and select **Launch game**. Keep the included DLLs beside the executables. No compiler, Python or emulator is needed.

The portable launcher checks GitHub for the latest stable release at startup. You can play offline and retry with **Check for updates**. Save any changed settings and close the game before confirming an update. The updater verifies the release size and SHA-256 digest with GitHub, replaces only listed program files and restarts the launcher. It does not upload game data. For manual updates, close the game and launcher, then extract the [latest ZIP](https://github.com/Spamroach/MSSagaNative/releases/latest) over the existing program files. Back up your saves before upgrading.

[Developer Tools](DEVELOPER_TOOLS.md) can start individual scenes, battles, maps and other tests. No original game files are included. Keep disc content out of commits, issues and pull requests.

## Build on Windows

Install Visual Studio 2022 or newer with Desktop development with C++, the Windows SDK and CMake tools. Install Python 3.10 or newer with the Windows Python launcher. The first build downloads pinned SDL3 and FFmpeg development packages. Allow roughly 1.6 GB for imported data plus space for the build.

From PowerShell in the repository root, replace the example path with the location of your own ISO.

```powershell
py -3 .\import_iso.py "D:\Games\MS Saga - A New Dawn (USA).iso"
.\build.ps1
.\build\Release\MSSagaLauncher.exe
```

The importer reads the ISO locally, checks SHA-256 hashes and places only the two required files in the ignored `disc_extracted` folder. It leaves the ISO untouched and refuses to overwrite an existing folder. Use `--out` to choose a new destination. If needed, browse to the imported folder in the launcher. It must contain `SLUS_212.70` and `AFSLIST0.AFS`. Both must stay on your machine.

To produce a portable ZIP, run `.\package.ps1` in PowerShell. This builds the programs, runs updater tests and packages only the files in `portable-files.txt`. Update `portable::version` in `portable.h` before tagging a new stable release. Attach the ZIP and checksum from the build folder to the matching vMAJOR.MINOR.PATCH release without renaming them.

## Playing

Press **M** in the field and select **Config**. Up and Down select a row. Left and Right preview a value. Confirm applies it, and the underline marks the saved value. Select OK or press Z to return. Reset Settings restores the original game defaults. Normal play keeps these options in game.cfg beside launcher.cfg. Developer tests use temporary settings.

Message Speed affects interactive text. Confirm once to finish a line and again to continue. Guide Map controls the minimap separately from the encounter radar. Sound switches the native mixer between stereo and mono.

In ordinary encounters, assign Defend, Charge and Switch to the keys shown in Config (Tab, Q and E by default). Assigning an occupied key swaps the two choices. Switch is available before the first command of a battle when the party can be rearranged. Tutorial battles keep their scripted commands. Cursor Memory remembers each pilot's previous battle command and weapon within an encounter.

Set display, input and mod options in the launcher. Start with mods disabled. Use the arrow keys to move and Enter to confirm. Z backs out of menus. F5 opens the save menu in supported field areas. In town, talk to a registered innkeeper or speak to Marie in her workshop and finish her dialogue. Choose **Save**, select a memory card and pick a file. Use Up/Down to change the selection, Enter to confirm and Z to go back. Overwriting requires a separate Yes. Select **Load Game** at the title screen to resume.

Each of the two virtual cards holds 16 native files. Card 1, file 01 keeps the original checkpoint.sav. These files use the PC save format. The native town loader currently supports nine of the fourteen town facility entries in the US executable. Only implemented maps and supported story states can be resumed.

The current build includes title and name entry, opening scenes, G System 01, the tutorial fight, early world travel and random encounters. Choose Fight, pick a weapon, switch targets with Left or Right and confirm. Up to five opponents can act. Confirm victory to keep HP, EXP and credit changes. Confirm defeat to retry or press Z to return to the field.

After the tutorial, Fritz joins in a Zaku I. Press **M** on the field to open camp.

- **Equip** assigns the salvaged Zaku Machine Gun and Iron Axe. Select a row with Up/Down, choose the GM pilot, Fritz or Bag with Left/Right and confirm. Each item has one owner. Knuckle and the GM's Head Vulcan stay available.
- **Switch** moves Fritz between active duty and reserve. **Status** uses Up/Down to change pilots and Left/Right to switch between pilot and suit details.
- **Item** lets you target an active suit. A Repair Kit restores up to 150 HP to an operational suit. A Regeneration Kit restores 50 HP to a disabled suit. Tuning items 888â€“890 improve durability, attack or mobility.
- **Tech** opens field recovery once Fritz joins. Use Left/Right to choose a pilot and Up/Down to choose a learned recovery technique. Confirm a target for single-suit recovery. Group techniques spend TP once.
- During a world encounter, issue orders to each active pilot. Use **Fight**, **Item**, or a learned **Technique** and confirm a target. Repair, High Repair and Full Repair cost 1 EN plus the TP shown in battle. Other techniques and Boost attacks remain incomplete. Press **Z** on Fritz's command screen to revise the first order. Inventory changes commit on victory. Retry restores the pre-battle state.

Joined pilots earn EXP in reserve as well as in battle. Knocked-out combatants miss that battleâ€™s award. The game reads each pilotâ€™s starting EXP, level thresholds and learned abilities from your disc. Levels stop at 50 and EXP at 5,000,000. Some learned abilities still lack a usable command.

Saves preserve equipment assignments, reserve choice, HP, TP expenditure, EXP, randomized stat growth and upgrades. Older saves use their recorded EXP plus each pilotâ€™s starting EXP. Growth rolls for prior levels are reconstructed deterministically. EXP lost to the old 65,535 limit cannot be recovered. Back up your save before switching versions. The current build reads older checkpoint formats, but earlier releases may reject newer saves.

## Visiting Marie

After the first dungeon, enter world gate 3546 to receive a radio call and see the yard arrival. Follow the path into Marie's workshop through gate 2938. Press Confirm to advance dialogue. The G System demonstration runs two more scenes with timed subtitles and ADX sound. Finish the conversation to receive Marie's Introduction. You can save on the world map after either visit. Older builds do not recognize these later story stages.

On returning to the world map, Fritz asks to visit the orphanage before Angelia. Walk onto the orphanage site near world coordinates (500, 850) to start the flashback. After the farewell, enter Angelia through gate 3534. Find Unicorn Base through doors 2803 and 2812. The meeting with Ox consumes the introduction and points you toward the Moon Ark. Return to the world map to save. Enter the Moon Ark at world gate 3500, southeast of Angelia. You can save inside the dungeon. The first scripted Zaku II fight is in room 11. Prepare both pilots before making contact. After the fight, the rescue scenes and personalized narration lead back to Marie's workshop. Talk to Marie for a hint, then enter the bedroom through door 2939 to meet Aeon. After the call from Ox, revisit Unicorn Base in Angelia for the Fort Verde briefing. Use Up or Down and confirm to answer Ox. Both choices lead to stage 23, where you can return to the world map and save. Stage 18 saves resume at the rescue.

## Fort Verde through Eisengrad

The replay now covers Fort Verde, the first Eisengrad visit, Port Marley, the Pirate Base, G System 02, the mining base and the return to Eisengrad. It exercises third-pilot combat, party changes, treasure, mission rewards and checkpoint recovery. Tests use scripted positioning, extra supplies and selected battle conditions. Normal travel, combat balance and optional events still need testing.

After the siege, Hal's rescue plays three animated scenes. Rezner leaves the party and the story resumes in the sleeping quarters. Leave the room to speak with Gavenger. Speak to the guards and meet Rezner before entering the palace. After the palace award, follow Akter and the messenger back to Hal. Choose either Gelgoog or Gyan data, then return to the world map and save.

Visit Marie's workshop for the Black Ticket. Return through the yard and enter the Black Market at gate 3539. You can leave the checkpoint or show the ticket to proceed. The automated route moves the player to event triggers, so it cannot verify uninterrupted travel between them.

## Towns and shopping

Use world gates 3537 and 3546 to explore the two town areas. Walk into exits to change rooms. Face a resident or counter and press Confirm to talk. Advance through the merchant's greeting to trade. Use Up/Down to browse, Left/Right to switch between buying and selling, and Confirm twice to trade one item. Cancel backs out. You can save on the world map or at a supported town facility.

The replay checks 206 town maps and 390 transfers. Protected chests now consume one Hacking Tool on successful collection. The battle HUD now uses the active pilot for the third party slot, including Vargas. Some residents still use default conversations. Rest and garage services, equipment customization, combat techniques and enemy tactics remain incomplete. Camera staging, lighting, effects and audio timing can differ from the PS2 version.

## Development

The C++20 runtime uses Direct3D 11 with a CPU fallback. The `recovered` directory contains the source routines used by the Windows adapters. The build does not require a separate decompilation checkout. The title uses the player's disc artwork.

To run the automated replay from the repository root, use an isolated working directory and settings file. Leave the generated files inside the ignored build tree.

```powershell
New-Item -ItemType Directory -Force build/replay | Out-Null
Push-Location build/replay
try {
    $env:SDL_AUDIO_DRIVER = 'dummy'
    $env:MSSAGA_AUDIT_ENCOUNTERS = '1'
    & ../Release/MSSagaPC.exe --data ../../disc_extracted --settings ./test.cfg --mods ./mods --smoke
} finally {
    Remove-Item Env:MSSAGA_AUDIT_ENCOUNTERS, Env:SDL_AUDIO_DRIVER -ErrorAction SilentlyContinue
    Pop-Location
}
```

The formation sweep checks one solo and one two-pilot turn for each referenced world team. A separate replay plays through a two-enemy encounter and checks targeting and retry with mixed and five-enemy groups. It also checks equipment, shared kit reservations, revival, save migration and a two-pilot victory. These tests do not establish full PS2 parity.

This project is unaffiliated with the original developers and rights holders. All game content and trademarks belong to their respective owners.
