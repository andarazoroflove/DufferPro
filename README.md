# Duffer Pro ⛳

> **High-Definition 2.5D Isometric Golf Simulation & Course Architect**  
> *Version `0.77-noonan`* (SemVer: `v0.7.7`) — Pure ANSI C99 · Windows · macOS Sonoma · Game Boy Advance

![Duffer Pro Title Screen](docs/screenshots/screenshot_splash.png)

---

## 🌟 Overview

- **Classic Retro Heritage:** Inspired by mid-2000s isometric gems (*Sid Meier's SimGolf*, *RollerCoaster Tycoon 3*) and *Caddyshack*.
- **Pure ANSI C99:** Built completely from scratch with zero OOP bloat, external math libraries, or GPU shader requirements.
- **Deterministic 16.16 Physics:** Zero floating-point drift in physics, wind, elevation vectors, or swing execution.
- **Three Environmental Themes:**
  - **Bushwood:** Georgian neoclassical clubhouse, caddyshack crew, and Carl Spackler vs. the Gopher.
  - **La Playa:** Desert plateau, giant cacti, tumbleweeds, rapids, Burning Man effigy, and dancing raver vs. police cart.
  - **Nocturnal Green:** Gothic Transylvanian castle, autumn foliage, coffin rock piles, dark monster lagoons, zombies, and Ash with his boomstick.
- **Multi-Platform Native Support:** Windows PC, macOS Sonoma (Universal 2: Apple Silicon + Intel), and bare-metal Game Boy Advance.
- **Full User Manual:** Detailed gameplay rules, club breakdowns, and course architect guides are in the [📖 Official User Manual](wiki/User-Manual.md).

---

## 📸 Screenshots

| Hole 1 Fairway & Bushwood Estate | Course Setup & Density Tuning |
| :---: | :---: |
| ![Hole 1 Gameplay](docs/screenshots/screenshot_play.png) | ![Course Setup](docs/screenshots/screenshot_setup.png) |

| La Playa Desert & Burning Man | Game Boy Advance Edition |
| :---: | :---: |
| ![La Playa Desert](docs/screenshots/screenshot_la_playa.png) | ![Game Boy Advance](docs/screenshots/screenshot_gba.png) |

---

## 🎮 Key Features

- **3-Click Swing Gauge (PC/Mac):**
  - Click 1: Start backswing.
  - Click 2: Lock power (with auto-bounce at 100%).
  - Click 3: Lock accuracy in the sweet spot (or shape hooks and slices).
- **Untimed Two-Click Aim & Shoot (GBA):**
  - Fluid D-Pad camera & high-speed center crosshair with live yardage & surface indicator.
  - Click 1 on `A`: Drop pin flag at aim location, display `LOCKED` badge, and return camera to ball.
  - Click 2 on `A`: Shoot with full power and precision.
  - Press D-Pad or `B` anytime to unlock and re-aim.
- **Full 14-Club Professional Bag:**
  - Driver (DR), 1W, 2W, 3W, 4I, 5I, 6I, 7I, 8I, 9I, Pitching Wedge (PW), Sand Wedge (SW), Lob Wedge (LW), and Putter (PT).
  - Fully distributed power calibration from 260 yards down to 25 yards.
  - Instant club cycling via `L` / `R` shoulder buttons (GBA) or `C` key (PC).
- **Sub-Tile Mouse Aiming:**
  - Click or drag anywhere to place the reticle ring.
  - Continuous coordinate inversion matches mouse pointer with sub-pixel precision.
  - Automatic club selection calibrated to target distance.
  - Complete launch immunity when hitting out of tree, bush, or boulder tiles.
- **Animated Characters & Strides:**
  - Golfer walks with alternating leg strides, arm swings, bobbing torso, and carried club.
  - Full address, backswing, contact, and follow-through animations.
- **Sneak On Mode:**
  - Quick rounds with randomized obstacle density and themes.
  - Watch out for the patrol ranger in his golf cart!
- **Play a Hole Mode:**
  - Full customization dashboard with 1–5 sliders for Trees, Bushes, Rocks, and Water.
  - Strict 70% natural obstacle safety clamp ensures playable fairway routing.
- **Replay Hole:**
  - Instant one-click restart (`R` key or UI button) for the exact same layout.
- **Live Course Architect (Design Mode):**
  - Sculpt 7 discrete elevation tiers with dynamic sedimentary cliff walls.
  - Paint fairways, greens, sand traps, cart paths, and bridges in real time.
- **Synthesized Audio Soundscape:**
  - 100% procedural audio: driver cracks, sweet-spot chimes, cup rattles, gallery cheers, and ambient clubhouse murmur.

---

## ⌨️ Controls

### PC & Mac (Desktop)
- **`Tab`:** Toggle between Play Mode and Course Architect (Design Mode)
- **`Left Click`:** Set aiming reticle / click ball or screen to swing
- **`Space`:** Universal 3-click swing trigger (Start $\to$ Power $\to$ Accuracy)
- **`R`:** Replay current hole layout
- **`C`:** Cycle clubs forward
- **`Arrow Keys` / `Right-Click Drag`:** Smooth isometric camera panning
- **`1`, `2`, `3`:** Design mode tool tabs (Terrain, Surfaces, Scenery)
- **`B`:** Toggle brush size (1×1 tile vs. 3×3 broad)
- **`Esc`:** Return to title screen / cancel tool

### Game Boy Advance (GBA)
- **`D-Pad`:** High-speed camera / crosshair navigation across course (auto-snaps magnetically when near pin)
- **`B` (held) + `D-Pad`:** Turbo camera pan
- **`A` (Click 1):** Drop target pin flag at crosshair (or snap to cup), linger on planted pin, lock aim, and center camera on ball
- **`A` (Click 2, when Locked):** Untimed shot execution with fast-paced ball trajectory
- **`D-Pad` / `B` (when Locked):** Unlock aim to reposition crosshair
- **`R` / `L`:** Cycle forward / backward through all 14 clubs (DR $\leftrightarrow$ LW / PT)
- **`Start`:** Randomize course hole layout and cycle theme (Bushwood $\leftrightarrow$ La Playa $\leftrightarrow$ Nocturnal Green)

### Anbernic RG-353V (Native PortMaster / EmulationStation Ports)
- **D-Pad:** Jumps one square at a time on the map (rapid tile construction in Build Mode / discrete square aim step in Play Mode)
- **Left Stick:** Smooth sub-pixel cursor movement in Build Mode / micro-precision 1-degree aiming & yardage tuning in Play Mode
- **L1 / R1 Shoulders:** Previous / Next club (Driver $\leftrightarrow$ Putter)
- **L2 / R2 Triggers:** Fine 1-degree precision aim
- **A Button:** Action (Start swing / Lock power / Lock sweetspot accuracy / Arrive at ball)
- **B Button:** Cancel swing / Re-center camera on ball
- **X Button:** Toggle Sneak On mode (Ranger pursuit!) / Brush size
- **Y Button:** Instant random course hole generator
- **Right Stick:** Free camera pan across course (Zero drift, deadzone 14,000)
- **Start:** Replay current hole from tee
- **Select:** Switch between Play Mode and Course Architect (Build Mode)

---

## 📦 Downloads & Releases (`v0.710-noonan` / `v0.7.10`)

| Package | Format | Direct Download | Details |
| :--- | :---: | :---: | :--- |
| **Anbernic RG-353V Port** | `.zip` (1.5 MB) | [Download Port](Duffer-anbernic-rg353v.zip) | Native ARM64 PortMaster / ES port (`ports/` SD card ready) |
| **All-in-One Release Bundle** | `.zip` (4.7 MB) | [Download ZIP](https://github.com/andarazoroflove/DufferPro/releases/download/v0.710-noonan/Duffer_Pro_v0.710-noonan.zip) | Windows, macOS Sonoma Universal 2, and GBA builds |
| **macOS Sonoma App** | `.zip` (1.9 MB) | [Download App](https://github.com/andarazoroflove/DufferPro/releases/download/v0.710-noonan/Duffer_Pro_macOS_Sonoma.zip) | Universal 2 `Duffer Pro.app` (Apple Silicon & Intel) |
| **Game Boy Advance ROM** | `.gba` (512 KB) | [Download ROM](release/anbernic/gba/duffer_pro.gba) | Real hardware & SuperCard / EverDrive / RetroArch ready |
| **Windows Standalone** | Executable | [View Folder](release/windows/) | `duffer_pro.exe` + `SDL2.dll` (no installer needed) |

---

## 🛠️ Building from Source

```bash
# Windows (MinGW)
mingw32-make clean && mingw32-make

# Anbernic RG-353V (ARM64 Ubuntu 20.04 / GLIBC 2.31 cross-compiler via Docker)
mingw32-make rg353v

# macOS Sonoma (Universal 2 via cross-toolchain or native clang)
mingw32-make mac

# Game Boy Advance (Bare-Metal ARM GCC)
mingw32-make gba
```

---

## 📚 Documentation & Guides

- [📖 Official User Manual](wiki/User-Manual.md) — Comprehensive player manual and strategy guide.
- [🏛️ Wiki Home](wiki/Home.md) — Documentation index and release notes.

---

## 🏷️ Versioning Scheme

- **Step Changes:** Incremented by `0.0.xx` on each step build (`0.7.5` $\to$ `0.7.6` $\to$ `0.7.7`...).
- **Milestone Rollover:** Increment the middle digit at `x.x.99` (`0.7.99` $\to$ `0.8.0`).
- **Published Releases:** Formal public releases are tagged and published strictly on ending multiples of 5 (e.g., `0.7.5`, `0.7.10`, `0.7.15`, ...).

