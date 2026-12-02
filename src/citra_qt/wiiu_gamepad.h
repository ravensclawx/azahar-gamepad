// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#pragma once

namespace Core {
class System;
}

/**
 * The Wii U GamePad in Azahar's window: what the GamePad shows and plays (input_common/wiiu_gamepad
 * is the connection, and its controls are the 3DS's through the "wiiu_gamepad" input engine). While
 * a game runs it shows the 3DS's screens as Configure > Controls > GamePad sets them (the bottom
 * screen alone, or both side by side) and plays the sound; while none runs it is not connected.
 */
namespace WiiUGamePad {

/// The microphone; after InputCommon::Init
void Init(Core::System& system);

/// The settings to the GamePad, and whether a game runs (connected only then)
void Update(Core::System& system, bool game_running);

/// Whether the GamePad is connected
bool IsConnected();

} // namespace WiiUGamePad
