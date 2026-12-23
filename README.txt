CRYSTALIS HD  (unofficial fan project, early test build)
=========================================================

A native Linux port of the NES game Crystalis with new graphics, wide 16:9 view,
new sound, and quality-of-life changes. It runs the original game code from YOUR
copy of the ROM. No game data is included here, and none ever will be.

You need: your own dump of "Crystalis (USA).nes" (iNES header, 393232 bytes).
The game checks it is the right file (the file's checksums must be):
    CRC32  F8F1865D
    MD5    7F305A2C8E55806C29BF7CEB036E83BD
    SHA-1  C9144B473AC2A3B9BF3EA8054AFF565460E5B2D4
The ROM is never modified. It is read each time you start.

RUN
    ./crystalis                 first start asks for the ROM (Enter / click to browse,
                                or drag the .nes onto the window). The path is remembered.
    ./crystalis /path/to/rom.nes

Needs: Linux x86-64 (any CPU from ~2009), a GPU/driver with SDL3 support (Wayland or X11).
SDL3 and OpenMP are bundled in ./lib. Built on a recent Arch-based distro; older systems
(glibc older than about 2.38) may refuse to start.

Saves/settings are kept in ~/.local/share/CrystalisHD/Crystalis/ (create an empty file
named "portable" next to the program to keep them beside it instead).
 - crystalis.sav            in-game battery save
 - save1-3.state            the three save slots on the start screen
 - crystalis.cfg/.opts      window and modifier options

CONTROLS (keyboard / gamepad)
    Arrows / left stick     move
    X  / bottom button      confirm, talk, NES A
    Z  / left button        sword (hold to charge) and equipped item, NES B
    Enter / Start           equipment menu        (Shift+Enter = the game's own Start screen)
    A / S   or  L/R bumper  swap sword
    F5 / F8                 quick save / quick load into the current slot
    M  or right stick click show/hide the map
    F1 art  F2 sound  F3 shadows  E effects  L lighting  W wide view  (toggles)
    F4 windowed/fullscreen    F11 fullscreen

OPTIONS (equipment menu -> options icon)
    windowed + window size; attack, EXP and damage-taken multipliers; ONE HIT DEATH;
    charge delay. Defaults give the normal game rules.

CHANGES TO THE GAME
    - level gates on bosses are removed (you may fight bosses out of order)
    - EXP leftover carries into the next level; level-up screen and +EXP popups
    - sword hit area matches the drawn swing; brief invincibility after enemy hits
    - push X to talk (no auto-talk); sword swap; charge-shot flies across the wide view
    - new equipment and shop menus, minimap, health bars, 3 save slots

KNOWN LIMITS
    This is a test build played start-to-finish by nobody yet. Expect bugs; please report
    what you did and where. Linux only for now. Some screens (intro cutscene, ending, name
    entry) still use the original look.

LEGAL
    Not affiliated with or endorsed by SNK, Nintendo or anyone who owns Crystalis.
    "Crystalis" belongs to its owners. Only use a ROM you own.

LICENSE: MIT (code only). Bundled: SDL3 (zlib license), libgomp/libomp (GCC runtime exception / LLVM license).
