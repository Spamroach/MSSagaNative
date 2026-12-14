# MS Saga developer tools

Open **MSSagaLauncher.exe**, select your extracted US disc, open **Developer Tools**, choose a mode and target, and click **Run test**. The launcher stays open for the next selection. **Launch game** always follows the normal title flow. Tests use the last saved graphics and input settings, ignore mods and create a disposable save slot. F12 exits a test. The tool selection resets when you close the launcher.

| Mode | What to try |
| --- | --- |
| Map explorer | Select Tohai 17765 to check furniture collision. F6 draws walkable floors in green, blockers in red and triggers in yellow. F7 toggles free camera. Use WASD to move, Q/E for height, arrows to turn and Shift for speed. |
| Battle simulator | Select one of 491 disc formations, an arena and a party. Each number in the formation is an enemy ID and each dash is an empty slot. Team 235 has five enemies. F7 pauses the field camera for inspection. |
| Battle camera | Preview one of 259 camera paths in a sample encounter. Space pauses, Left and Right step one frame, R restarts, and Escape exits. Target-relative paths use a sample enemy as the anchor. |
| Cutscene viewer | Scene 8 shows the GM visor. Scene 11 shows the fire. Enter or Escape ends the scene. The available IDs run from 0 through 49 with 30 and 48 omitted. Scene 49 shows the DN11 courtyard. |
| Story stage | Set a map and stage from 1 to 156. The initial party and inventory are synthetic. Use a normal checkpoint when testing earlier decisions, quest flags or exact inventory. |
| Music and jingles | Change tracks with Left and Right. Space pauses and resumes. Escape exits. |
| Sound effects | Left and Right change cues. Space replays a sound. Compare 0x106 for Tristan, 0x10C for the suit and 0x10D for hover. Six silent disc entries are labeled. |
