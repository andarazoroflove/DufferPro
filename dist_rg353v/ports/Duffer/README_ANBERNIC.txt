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
     /roms/ports/Duffer/libs/libSDL2-2.0.so.0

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
    D-Pad Left / Right      : Aim Angle (Fine adjustment)
    Left Analog Stick       : Aim Angle (Smooth rotation)
    D-Pad Up / Down         : Cycle Club (Wood / Iron / Wedge / Putter)
    L1 / R1 Shoulder Buttons: Previous / Next Club
    L2 / R2 Triggers        : Precision 1-Degree Aim Adjust
    [A] Button              : Action Key:
                              - Click 1: Start 3-Click Swing
                              - Click 2: Lock Power
                              - Click 3: Lock Sweetspot Accuracy & Hit!
                              - While walking/jumping: Instant arrive at ball!
    [B] Button              : Cancel Swing / Center Camera on Ball
    [X] Button              : Toggle SNEAK ON Mode / Avoid Marshall Ranger
    [Y] Button              : Generate Random Hole (Instant New Course!)
    Right Analog Stick      : Pan Camera freely across course
    START Button            : Replay Current Hole from Tee
    SELECT Button           : Switch to COURSE BUILDER MODE

  COURSE BUILDER MODE:
    Left Stick / D-Pad      : Move Construction Cursor
    [A] Button              : Paint / Apply Selected Tool (Green, Sand, Water, etc.)
    [B] Button              : Bulldoze / Clear
    [X] Button              : Toggle Brush Size (1x1 <-> 2x2)
    L1 / R1 Shoulder Buttons: Cycle Construction Tools
    SELECT Button           : Return to Play Mode

================================================================================
2. OPTION 2: GBA ROM (RETROARCH / mGBA / gpSP)
================================================================================
Also included is the authentic bare-metal GBA cartridge ROM (duffer_pro.gba).

INSTALLATION:
1. Copy "duffer_pro.gba" into your SD card's "gba" folder:
   /roms/gba/duffer_pro.gba  (or /roms2/gba/duffer_pro.gba)
2. In EmulationStation, go to Game Boy Advance, select "DUFFER PRO", and play!

CONTROLS (GBA):
  D-Pad Left / Right : Aim Stick & Flag
  D-Pad Up / Down    : Change Club
  [A] Button         : Drop Aim Flag (Sound Chimes + Camera Pops to Golfer) ->
                       Press [A] again to Take Shot!
  [B] Button         : Pick Up Flag / Re-Aim
  L / R Shoulders    : Cycle Club
  START              : Randomize Hole & Theme
  SELECT             : Look Ahead Mode / Pan to Green
================================================================================
