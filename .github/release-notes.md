**Azahar with the Wii U GamePad as the 3DS's touch screen.**

**New in this release: amiibo.** Put an amiibo on the GamePad's NFC touchpoint while a game runs and Azahar loads it, as File › Load Amiibo does; lift it off and it is removed. Needs wup-homebrew 2.2 and the Azahar app 1.1 from the App Store.

1. On the GamePad (with [wup-homebrew](https://github.com/ravensclawx/wup-homebrew) 2.2 or later for amiibo): get **Azahar** from the Homebrew Menu's App Store (+) and open it.
2. On your computer, on the same network: download wup-azahar below for your system and open it.
3. Load a 3DS game. The bottom screen appears on the GamePad: touch it, play with its buttons and sticks, tilt it, hear the sound, talk into its microphone and use its camera.

| System | File |
|---|---|
| macOS (Apple silicon and Intel) | `wup-azahar-…-macOS.zip`: unzip, then right-click **Azahar** › **Open** the first time (it is not notarized), and allow it to find devices on your local network |
| Windows | `wup-azahar-…-Windows-x86_64.zip` (or the installer) |
| Linux | `wup-azahar-…-Linux-x86_64.AppImage`: make it executable and run it |

Emulation › Configure › Controls › **GamePad**: the bottom screen alone or Side by Side, the sound on the GamePad, the computer or both, its microphone and motion sensors. Its camera: Configure › System › Camera › Camera Image Source › **Wii U GamePad** (not in the Intel macOS build, which has no FFmpeg).

Based on Azahar (GPL-2.0-or-later). wup-azahar is not made by the Azahar team; bugs with the GamePad belong here, not with them.
