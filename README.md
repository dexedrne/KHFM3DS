# KHFM Action · New 3DS, PS Vita and iPhone

[Download Action Preview 2](https://github.com/dexedrne/KHFM3DS/releases/tag/action-v0.1.1) · [Vita installation](README.vita.md#installing-on-the-vita) · [New 3DS installation](#playing)

Build Drive with three clean hits, then choose between a healing combo and a counter. This fork of [KHFM3DS](https://github.com/zapputeevee/KHFM3DS) uses the shared Final Mix command, motion and damage routines on both handhelds.

**Experimental.** Host tests cover command input, hit rewards, the air burst and model conversion. Neither console has been play-tested with these changes. Back up your memory card folder before trying the preview. The apps have separate install IDs from the original ports but share their data and save folders.

## KHSMC for iPhone

KHSMC uses your PS2 Final Mix disc, the handheld decomp’s function maps and [PS2Apple](https://github.com/royilkom-alt/PS2Apple/tree/15086028ae00be887ad966aa75e7035f95d77bc7) to compile the game for arm64. The local build runs a desktop boot test, then packages a private IPA with touch controls, the Sora combat profile and an empty formatted memory card. Keep the resulting IPA private. It contains translated game code.

On an Apple Silicon Mac with Xcode, Homebrew CMake and Ninja, Python 3.12 or newer and [mymcplus](https://pypi.org/project/mymcplus/), run these commands in the repository.

```sh
git submodule update --init decomp
bash iphone/build.sh "/path/to/kh1.iso"
```

Run `bash iphone/build.sh --check` on a Mac to test combat and compile the iPhone controls without a disc.

Sign KHSMC.ipa for your phone, install it and select the same ISO in Files. You can also put the image in the app’s Documents folder as `kh1.iso`. Save at a save point before closing the app.

Tap **Play** on the beach screen or press **Menu** or **B** on a controller. The in-game title and save picker use the original menu. Tap a title row or use the D-pad and **B**. In the save picker use the D-pad, **B** to confirm and **A** to go back. Portrait keeps the game at 4:3 above the controls. Landscape fills the display by default. Select **Settings → Graphics → Original 4:3** to keep the original proportions in landscape. Reduced output resolution is the new default. Choose Display in Graphics for full resolution.

Press **B** on Attack to start a chain and hold it to keep swinging. After closing a menu, release **B** and press again. A tap during recovery queues for the next opening for up to five more command updates.

The compact command list follows the game's cursor, disabled commands and battle state. Use the D-pad to navigate. Submenus and special commands keep their original display.

To dress Sora in the black coat, install NumPy for the Python interpreter used by the build and set `KHSMC_COAT` to the absolute path of your own compatible `FAE_ROXAS.mdlx` before building. The converter uses your disc's field skeleton. It preserves Sora's head, animations and weapon. Change **Settings → Controls → Black coat** before playing to switch back. Cinematics and special world outfits use separate models. The hem can clip in wide poses.

If you already have VU1 program captures from the same game, point `KHSMC_VU1` to their local directory when building. The build compiles them with the programs collected by the boot probe. Keep the captures, converted model and IPA private.

| Xbox layout | Original prompt | Action |
| --- | --- | --- |
| Left stick | Left stick | Move |
| B | Circle | Attack or confirm |
| A | Cross | Jump or cancel |
| X | Square | Evade or dash in the air |
| Y | Triangle | Context action |
| Hold Y, tap B or X | Triangle + Circle or Square | Light or Shadow at three Drive bars |

With **Action** touch controls, drag anywhere clear of the buttons on the left to move or on the right to look. The sticks follow your thumbs. Slide between buttons to change commands, or hold two fingers for a combo. **Menu** sends Start and **Select** sends Select. Each L1 shortcut holds the shoulder and its letter together.

Use **Settings → Controls** to switch to fixed sticks, change look sensitivity or hide the arrows and shortcuts. Choose **Custom** to use your saved button positions. The touch buttons and Drive hints use Xbox letters. The game’s own tutorial art still uses PlayStation symbols.

Experimental on iOS 18 and later. Startup and early tutorial checks cover the English v2.001 image. Full story progression, every battle and save recovery still need testing. The build uses PS2Apple’s GPL launcher and MIT runtime with SDL3, wgpu-native and Play MPEG. The package includes the component notices.

## Choose a fighter

Install the package for your device. Put your own PS2 Final Mix disc image beside the settings file as `kh1.iso`. Add or update the line below in that file, then restart the game. Keep any other settings you already use.

| Device | Package | Settings file | Sora | Roxas profile |
| --- | --- | --- | --- | --- |
| New 3DS, New 3DS XL or New 2DS XL | CIA | `/3ds/kh1/env.txt` | `KH1_ACTION=1` | `KH1_ACTION=2` |
| Vita | VPK | `ux0:data/kh1/config.txt` | `action=1` | `action=2` |

Omit the setting or use zero for the original controls. Sora repeats attacks every nine command updates and bursts for six. The Roxas profile repeats every six updates and bursts for nine. It works without the optional field costume.

## Fight

In a battle, leave the cursor on **Attack**. Hold the attack button to chain swings. A tap while Attack is grey can wait up to five more command updates for an opening. The game still decides when a swing is legal. Party hits and blocked hits earn no Drive. Hits have to land at least 12 updates apart to earn separate bars.

| Move | New 3DS | Vita (Japanese layout) |
| --- | --- | --- |
| Attack | A | Circle |
| Jump | B | Cross |
| Air burst | Steer in a jump and tap Y | Steer in a jump and tap Square |
| Light Drive | Hold X and tap A | Hold Triangle and tap Circle |
| Shadow Drive | Hold X and tap Y | Hold Triangle and tap Square |

Start each jump with one burst. It boosts movement and gives no invulnerability. With swapped Vita buttons, use the button mapped to Attack. The Drive meter appears in the lower map header on New 3DS and above the field on Vita.

- **Light** spends three bars. Land three hits within 90 updates of each other to add four damage and recover up to six HP. Each hit needs at least 12 updates of separation.
- **Shadow** spends three bars. Air burst, then connect within 90 updates for a 50% damage bonus rounded down. Each burst arms one counter. With the **Roxas** profile, landing the bonus damage in the air restores your burst. Finish the current burst before tapping again.

Both last 480 command updates. The displayed seconds assume 60 updates per second. The meter resets outside battle.

## Local Roxas costume

Use Python 3 with NumPy and your own compatible `FAE_ROXAS.mdlx`. Run this from the repository root, then put `roxas.bin` next to `kh1.iso` and select profile 2.

```sh
python3 tools/action/roxas.py /path/to/FAE_ROXAS.mdlx roxas.bin
```

For an optional second blade, run this command instead. Use a new output path if you already have a costume. You can also use `W_EX010_ROXAS_LIGHT.mdlx`.

```sh
python3 tools/action/roxas.py /path/to/FAE_ROXAS.mdlx roxas.bin --blade /path/to/W_EX010_ROXAS_DARK.mdlx
```

The head and optional blade follow the standard field rig. The second blade is cosmetic and stays on the free hand outside combat. It can clip through the body. The body, main weapon, motion, hitboxes, portraits and story are still Sora’s. Special world models and cinematics have no dedicated replacements. Remove the file to keep the faster profile with the original model. Keep the generated file private.

## Test the combat rules

```sh
make test-action
```

Build the two ports in separate checkouts or build Vita first. The New 3DS preparation step applies its own patches inside the decompilation submodule. Both builds require a local disc image. The English v2.001 patch is supported by the preparation step.

## Original New 3DS port

An unofficial fan port of **Kingdom Hearts Final Mix** (PS2) to the New Nintendo 3DS. Beta.

It is not made, approved or supported by Disney or Square Enix. Kingdom Hearts, its name, its logo and everything in the game belong to them.

## No game data

Neither this repository nor the built program holds the game's data. You need your own copy of the game as a disc image. Please do not ask
for one, and do not post one, or files made from one, in the issues.

## Upstream New 3DS status

| | |
|---|---|
| Title, menus, saving, rooms, fights, scenes, films, sound | run |
| Speed | The aim is 30 pictures a second everywhere. Most rooms hold it. Busy places can still dip below it: Traverse Town's First District with a fight in it, Kurt Zisa, and the last rooms of the End of the World |
| Start to finish | Not played through on a console yet. The final boss and the scenes after it have been seen in the emulator |
| Discs | The English fan patch is tested. The Japanese original and the Portuguese and Spanish patches are recognised, not tested |
| Known faults | The Guard Armor's feet stand still in one match of the Olympus Coliseum's cups with the English patch, which has lost their two scripts. The load menu may open on the first save, not the newest: look at the slot before you load or save |
| Consoles | New 3DS, New 3DS XL and New 2DS XL. The old 3DS and 2DS do not work: the game needs the New models' memory and processor |

## Playing

1. You need a New model with [Luma3DS](https://github.com/LumaTeam/Luma3DS) and about 5 GB free on the SD card.
2. Make a disc image of your own game. For English, apply the English fan patch to it on a computer first. The port reads the language from the
   image and patches nothing itself.
3. Copy it to the SD card as `/3ds/kh1/kh1.iso`.
4. Install `kh1-3ds.cia` with FBI and start *Kingdom Hearts Final Mix 3D* from the HOME Menu.

START during a scene opens a pause menu with *Skip Scene*. Saves are in `/3ds/kh1/mc0/`: copy that folder now and then.

## Reporting a problem

Say where you were and what you were doing. **Before starting the game again**, copy these from the SD card and attach them:

- `/3ds/kh1/log.txt`
- `/3ds/kh1/stuck.txt`, if it is there. Delete it from the card afterwards, so that an old one does not come along next time
- the newest file in `/luma/dumps/arm11/`, if Luma3DS showed an error screen

If you have started the game again already, the log you want is `log_1_ago.txt`. Please do not post `report_*`, `shot_*` or `freeze.bin`: they are
made from the game's pictures and models.

## Building

You need Python 3.11 or later, git, make, Docker (with about 4 GB of memory for it) and your own disc image. Docker fetches the compiler, and
`debian:trixie-slim` for the packing.

```bash
git clone https://github.com/dexedrne/KHFM3DS
cd KHFM3DS
python3 -I tools/n3ds/prepare.py /path/to/your/kh1.iso
bash tools/n3ds/release.sh
```

`prepare.py` fetches the decompilation, applies `patches/decomp-3ds.patch` to it and takes the files the build needs from your image. They stay on
your computer. `release.sh` builds `out/n3ds/kh1-arm` and then checks that the program holds no bytes of the disc. To pack a CIA too, set `MAKEROM`
([makerom](https://github.com/3DSGuy/Project_CTR), for your computer) and `BANNERTOOL` (bannertool, its x86-64 Linux build) to the two programs: the
result is `build/3ds/kh1-3ds.cia`.

How the port works: [host/n3ds/README.md](host/n3ds/README.md).

## Credits

The handheld fork builds on [zapputeevee’s New 3DS port](https://github.com/zapputeevee/KHFM3DS) and the projects credited below.

- [kh1-vita](https://github.com/ShayVD/kh1-vita) by ShayVD and contributors: the PS Vita port this one is made from. Its history is kept here, and its
  own README is [README.vita.md](README.vita.md).
- [kh1-decomp](https://github.com/ShayVD/kh1-decomp): the decompilation of the game.
- [devkitPro](https://devkitpro.org), libctru and citro3d: the 3DS tools and libraries.
- [Azahar](https://github.com/azahar-emu/azahar): the emulator the tests run in.

- KH2FM-new3ds and [MKW-3DS](https://github.com/MiniBandit/MKW-3DS): what they found out about the console's sound and graphics chip.

The code is under the [MIT licence](LICENSE), as the projects it comes from, except `host/n3ds/queue.c` (altered from citro3d, zlib licence, in the
file) and `third_party/` (each folder's own licence). The licences cover the code only, not the game.
