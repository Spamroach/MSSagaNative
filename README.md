# MS Saga Native

Experimental, unofficial Windows x64 port of *MS Saga: A New Dawn*. The opening and early exploration are playable in parts. Expect unfinished scenes, combat behavior and progression. This is a source release.

**Bring your own unmodified US PlayStation 2 ISO (SLUS-21270).** No disc image, game executable, asset archive, artwork, audio, saves or prebuilt game is supplied. Please keep disc content out of commits, issues and pull requests.

## Build on Windows

Install Visual Studio 2022 or newer with Desktop development with C++, the Windows SDK and CMake tools. Install Python 3.10 or newer with the Windows Python launcher. The first build downloads pinned SDL3 and FFmpeg development packages. Allow roughly 1.6 GB for imported data plus space for the build.

From PowerShell in the repository root, replace the example path with the location of your own ISO.

```powershell
py -3 .\import_iso.py "D:\Games\MS Saga - A New Dawn (USA).iso"
.\build.ps1
.\build\Release\MSSagaLauncher.exe
```

The importer reads the ISO locally, checks SHA-256 hashes and places only the two required files in the ignored `disc_extracted` folder. It leaves the ISO untouched and refuses to overwrite an existing folder. Use `--out` to choose a new destination. If needed, browse to the imported folder in the launcher. It must contain `SLUS_212.70` and `AFSLIST0.AFS`. Both must stay on your machine.

## Playing

Set display, input and mod options in the launcher. Start with mods disabled. Use the arrow keys to move and Enter to confirm. Z backs out of menus. F5 writes a single checkpoint in supported field areas.

The current build includes title and name entry, opening scenes, G System 01, the tutorial fight, early world travel and random encounters. Choose Fight, pick a weapon, switch targets with Left or Right and confirm. Up to five opponents can act. Confirm victory to keep HP, EXP and credit changes. Confirm defeat to retry or press Z to return to the field.

The player currently controls one suit. Enemy tactics, camera work, animation, leveling, drops, party commands and later story events remain incomplete. The game cannot be played through to the end yet.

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

The formation sweep checks one turn for each referenced world team. A separate replay plays through a two-enemy encounter and checks targeting and retry with mixed and five-enemy groups. These tests do not establish full PS2 parity.

This project is unaffiliated with the original developers and rights holders. All game content and trademarks belong to their respective owners.
