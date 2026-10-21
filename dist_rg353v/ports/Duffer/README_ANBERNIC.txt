================================================================================
          DUFFER PRO - ANBERNIC RG-353V HANDHELD INSTALLATION GUIDE
================================================================================

Target Hardware: Anbernic RG-353V (Rockchip RK3566, ARM64 Cortex-A55, Mali-G52)
Operating System: Stock Linux OS, ArkOS, JELOS, ROCKNIX, AmberELEC, PortMaster
Display:         3.5-inch 640x480 IPS Display (Pixel-Perfect 4:3 Scaling @ 60 FPS)

================================================================================
1. OPTION 1: NATIVE RG-353V PORT (PORTMASTER / EMULATIONSTATION PORTS)
================================================================================
This is the full-fidelity native ARM64 Linux engine compiled with GLIBC 2.31,
running at a locked 60 FPS with full stereo ambient audio, all 3 resort themes,
and complete handheld controls.

INSTALLATION (SD CARD COPY):
1. Insert your Anbernic SD Card into your PC.
2. Extract or copy the "ports" directory from this package to your ROMs partition:
   
   If using Single SD Card (TF1):
     /roms/ports/Duffer.sh
     /roms/ports/Duffer/Duffer.aarch64
     /roms/ports/Duffer/Duffer.gptk
     /roms/ports/Duffer/gamecontrollerdb.txt
     /roms/ports/Duffer/cover.png
     /roms/ports/Duffer/title.png
     /roms/ports/Duffer/README_ANBERNIC.txt
     /roms/ports/Duffer/libs/libSDL2-2.0.so.0
     /roms/ports/Duffer/libs/libSDL2.so

   If using Two SD Cards (TF2 - Game Card):
     Copy Duffer.sh and the Duffer/ directory directly into the "ports" folder
     on the TF2 card.

3. Insert SD card back into Anbernic RG-353V, power on, go to the "PORTS" menu,
   select "Duffer Pro", and press [A]!

--------------------------------------------------------------------------------
HANDHELD CONTROLS (NATIVE PORT):
--------------------------------------------------------------------------------
  TITLE / SPLASH SCREEN:
    D-Pad Up/Down/Left/Right: Select between [PLAY A HOLE] and [SNEAK ON]
    [A] Button / START      : Confirm Selection
    [X] Button / [Y] Button : Quick-Launch SNEAK ON (Avoid the Ranger!)
    [B] Button / SELECT     : Exit to EmulationStation

  IN-GAME (PLAY MODE):
    D-Pad Up/Down/Left/Right: Jump Aim Reticle ONE SQUARE AT A TIME on map!
    Left Analog Stick       : Micro-Precision Aiming:
                              - Tilt Left / Right: Ultra-precise 1-degree rotation
                              - Tilt Up / Down: 1-yard distance fine-tuning
    L1 / R1 Shoulder Buttons: Previous / Next Club (1W Driver <-> Putter)
    L2 / R2 Triggers        : Camera Zoom! (2 zoom steps: 1.0x -> 1.35x -> 1.75x)
    [A] Button              : Game Boy Flag & Swing Action:
                              - If Aiming: Drop & Lock Aim Flag at target (plays chime
                                confirmation ding) and camera snaps instantly to golfer!
                              - At Golfer: Start 3-Click Swing Gauge (Giant bottom bar)
                              - Click 2: Lock Power
                              - Click 3: Lock Sweetspot Accuracy & Hit!
                              - While walking/jumping: Instant arrive at ball!
    [B] Button              : Pick up Aim Flag / Unlock Aim -> Camera snaps to reticle
                              to re-aim!
    [X] Button              : Toggle SNEAK ON Mode / Avoid Marshall Ranger
    [Y] Button              : Generate Random Hole (Instant New Course!)
    Right Analog Stick      : Pan Camera freely across course (Zero drift, deadzone 14000)
    START Button            : Replay Current Hole from Tee
    SELECT Button           : Cleanly Exit Game to EmulationStation / PortMaster

  COURSE ARCHITECT (EDIT MODE):
    Continuous 22-Tool Palette (No Tabs):
    L1 / R1 Shoulder Buttons: Move continuously between all 22 construction items
    D-Pad Up/Down/Left/Right:
      - In Choosing Phase   : Cycle through tools in carousel
      - In Placing Phase    : JUMP ONE SQUARE AT A TIME on the map
    Left Analog Stick       :
      - In Choosing Phase   : Cycle tools
      - In Placing Phase    : Glide cursor smoothly across the map
    [A] Button              :
      - In Choosing Phase   : Confirm selected tool and enter Placing Phase
      - In Placing Phase    : Paint / Apply tool repeatedly on map
    [B] Button              : Return from Placing Phase back to Choosing Phase
    [X] Button              : Toggle Brush Size (1x1 <-> 3x3)
    L2 / R2 Triggers        : Zoom camera in/out (2 zoom levels)
    SELECT Button           : Cleanly Exit Game to EmulationStation / PortMaster

================================================================================
2. OPTION 2: GBA ROM (RETROARCH / mGBA / gpSP)
================================================================================
Also included is the authentic bare-metal GBA cartridge ROM (duffer_pro.gba).

INSTALLATION:
1. Copy "duffer_pro.gba" into your SD card's "gba" folder:
   /roms/gba/duffer_pro.gba  (or /roms2/gba/duffer_pro.gba)
2. (Optional) Copy "duffer_pro.sav" alongside the ROM for pre-configured 64KB save data.
3. Open Game Boy Advance in EmulationStation, select "DUFFER PRO", and play!

CONTROLS (GBA):
  D-Pad Left / Right : Aim Stick & Flag (magnetic pin snap)
  D-Pad Up / Down    : Change Club
  [A] Button         : Drop Aim Flag (Sound Chimes + Camera Pops to Golfer) ->
                       Press [A] again to Take Shot!
  [B] Button         : Pick Up Flag / Re-Aim
  L / R Shoulders    : Cycle Club
  START              : Randomize Hole & Theme
  SELECT             : Look Ahead Mode / Pan to Green
================================================================================
