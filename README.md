# Scarlet Assist - Analyzer

**Touhou 6 New Classic · Windows x64 · v3.0.0**

Practice an attack, inspect a hit frame by frame and test a different route. Scarlet Assist runs inside the game. Scarlet Studio opens replays, captures and training scenarios in a separate window.

[Download the Windows build](https://github.com/haszKEJL/touhou6-new-classic-autododge-analyzer/releases/latest) · [Instrukcja po polsku](STUDIO_PL.txt) · [Quick start](START_HERE.txt)

![Scarlet Studio compares five escape routes and four risk maps](docs/studio.png)

## Start here

1. Close the game before updating. Extract the entire release ZIP into a new directory.
2. Start `th06nc.exe`, launch `run.bat` and return to the game. **Insert** opens the panel. Pause the game first as the panel only suspends automation.
3. Run `studio.bat` for offline analysis. A replay supplies inputs and scores. Attach a matching `.srec` or trace for measured positions, bullets, enemies and lasers.

| Key | Action |
| --- | --- |
| F5 | Autoplay handles movement, focus, shooting and pickups |
| F6 | Autobomb attempts a bomb when an escape is unlikely |
| F7 | Collect power items |
| F8 | Correct dangerous movement |
| F9 | Stop automation and clear active assistance layers |
| Insert | Show or hide the panel |

## In-game assistance

| Game | Visual layers |
| --- | --- |
| ![Gameplay panel](docs/menu.png) | ![Collision layers](docs/hitboxes.png) |

**Gameplay.** Assign toggle or hold bindings, switch between training, record and 1CC presets, or customize individual controls. Score priority favors valuable drops. RAGE adds more aggressive collection. Humanizer favors steadier taps. In Autoplay, 1CC disables automatic bombs. Background Autoplay uses game-local input while the window is unfocused. Keep the game unminimized.

**Visuals.** Toggle enemy contact and target boxes, player hitbox, bullet outlines, laser warnings, the collection line and a nearby-threat filter. View the planned path, edit Extra waypoints, record a route or reload saved routes without restarting. The direction hint gives a manual cue. Dialogue and ending fast-forward use the game's own controls and may leave mandatory scenes visible.

### Route → Assist + → HUD / REC

![Status bar, recording, and restart controls](docs/hud.png)

| Feature | How it works |
| --- | --- |
| Boss DPS Priority | Aim below a vulnerable boss's projected position while retaining the collision search. |
| Anti-Jitter | Penalize unnecessary turns and ignore tiny firing-lane corrections. |
| Safe Zone | Highlight tiles with estimated clearance over the next eight frames. |
| Danger Meter | Color a gauge according to the risk of standing still over 12 frames. |
| Ghost Autoplay | Stay in manual control and follow the proposed path and translucent future position. |
| Death Countdown | Estimate time to first contact over 60 frames using recent velocity and known obstacles. |
| Live Statistics | Count close escapes, observed hits and bomb activations. Estimate time firing under a vulnerable boss. |
| Custom HUD | Move the status bar with X/Y, adjust scale and opacity. |
| Auto Recording | Save local SREC segments by stage and spell. Non-spell sections use card-1. Long segments split automatically. |
| Assist + preferences | Remember visual options, firing priority, steering, recording, profiles, HUD and the 1CC threshold. Ghost and automatic retries are session-only. |
| Spell Practice retry | Confirm Retry when the supported result panel already selects it. |
| Auto Stage Restart | Request pause and restart after a death in stage practice. |
| Auto 1CC Restart | Request a fresh run after 1–9 observed losses. This is separate from the bomb-free 1CC preset. |
| Auto Continue | Accept an eligible story continue. This consumes a credit. Leave it off for a single-credit run. |
| Card profiles | Load the safety or firing preset generated for the current spell in Studio. |

Restarts can discard a run. Keep the game in front. Retry uses Esc followed by R only after pause is detected. A transition directly to Game Over may prevent the restart. These new menu flows have only been tested offline.

## Scarlet Studio

### Replay Edit

![Input tracks and the preview board](docs/editor.png)

- **Replay analyzer and library** inspect scores, stages, events, spells, shots, focus and bombs. Archive the highest scoring valid runs by category. Open A/B for side-by-side comparison or overlay a ghost.
- **Four replays** share a stage clock. Compare end score, points gained per minute, shot uptime as an aggression proxy, estimated misses, focus and bomb presses per minute.
- **Piano Roll** edits movement, focus, fire and bomb inputs. Select ranges, filter inputs, loop, mark frames, undo, redo, take over manually or with the bot, branch and restore autosaves. Save a separate replay or stage with an updated checksum.
- **Smart Sync** matches movement against recorded inputs for A and B. Ambiguous local matches trigger a wider search. Check drift and adjust the offset manually if movement is repetitive.
- **Preview** supports zoom, fullscreen, cinema view, colors, hitboxes, risk heatmaps, nearest projectile, and 10/30/60-frame trajectories.
- **Export** saves PNG, silent MP4 at 60 FPS or GIF at 30 FPS. Video includes the Studio board, selected layers, trails, inputs, hit count, bomb presses and firing time percentage. Install FFmpeg with libx264 alongside Studio or on PATH for video.

### Training → Analyzer / TAS

![Decision branches and death density in Studio](docs/analyzer.png)

| Tool | What to look for |
| --- | --- |
| Decision tree | Expand 17 stationary, normal and focused choices. Compare scores, endpoint, minimum clearance and rejected collisions over up to 30 frames. This is a local model of straight moves. |
| Reaction Analyzer | Find the latest viable straight dodge up to 45 frames before a nearby hit and jump to that frame. |
| Death map | Scan SREC, death logs and traces under the local data directory. Counts include overlapping files. |
| Generate card profiles | Use at least 60 observed SREC frames per stage and spell. A hit or over 10% close exposure selects steadier defensive movement. Otherwise enable boss priority too. |
| Five escapes | Rank up to five distinct directions with different speeds and stopping times. |
| Risk maps | Compare four moments of a recorded attack with adjustable spacing. |
| DPS analysis | Estimate time on and off the firing line and jump to the first positioning loss. Damage and homing shots are not simulated. |
| TAS Optimizer | Search for safer or faster inputs with 1–8 workers. Compare the original and candidate paths. |
| Single repair | Optimize the interval around the closest contact within 120 frames. |
| Batch repair | Search successive collision windows in the selected range. Keep a proposal only if total contact frames decrease. Apply the series as one undoable edit. |

### Capture, diagnostics and scenarios

![Custom bullet waves and rotating laser](docs/training.png)

- **Live view** records SREC, holds recent frames, exports short clips and sends selected segments to the editor. The black box saves recent movement and obstacle data around a death for frame-by-frame review.
- **Scenarios** combine bullet waves, rotating lasers and moving bosses. Save or load a pattern, play manually or run the bot, and optionally restart on hit.
- **Simulator and Auto-Tuner** compare parameter sets on recorded and synthetic attacks. Extra route tuning proposes safer waypoints from captures. Compare the bundled 2.6.0 engine with the current one and inspect foreground vs. background input statistics.
- **Diagnostics** checks the executable and shows build compatibility. Settings, logs and captures stay under `%LOCALAPPDATA%\TouhouAssist`. Monitor disk use when Auto REC is enabled.

Screenshots show the actual interface rendered with synthetic test data. The game and player replays are excluded.

## Compatibility and limits

Windows x64, DirectX 11 and Touhou 6 New Classic. The original 2002 game is unsupported. The launcher checks required layouts before enabling assistance. Stage-specific telemetry and menu automation require the recognized Steam executable with SHA-256 `aaaf4bb974a4e652cd5a7a573af6c28104d5d413d7594df9115358c053f23b55`.

The simulator reuses recorded obstacles. A change to movement can change aimed shots, stage timing or later events in the game. Check edited copies in-game. Timing assumes 60 simulation frames per second.

## Build and test

Use a Windows x64 C++20 toolchain. Dear ImGui and MinHook are included under `vendor` with their licenses. With MinGW-w64 on PATH run `build.bat`, then `.\package.ps1 -SkipBuild` in PowerShell. For CMake with Visual Studio use

```bat
cmake -S . -B build/cmake -A x64
cmake --build build/cmake --config Release
ctest --test-dir build/cmake -C Release --output-on-failure
```

The test programs cover planner behavior, keyboard mapping, menu interaction, the Studio interface and replay tools. Media tests additionally need FFmpeg. Developer benchmarks live under `tests/`.
