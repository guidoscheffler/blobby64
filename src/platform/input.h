/*=============================================================================
Blobby 64 — a port of Blobby Volley 2 to the Nintendo 64
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)
Copyright (C) 2026 Guido Scheffler (Blobby 64 port)

This file is part of Blobby 64, a modified version of Blobby Volley 2 v1.1.1.
It was written or adapted from the Blobby Volley 2 sources in 2026 for the
Nintendo 64 port. CREDITS.md records what was adapted from which upstream file.

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

// Controller input layer:
//  - D-pad or analog stick left/right to move, with a dead zone on the stick;
//  - A to jump;
//  - Start to pause/resume; menus: up/down move, A confirm, B back;
//  - all four ports share the menus;
//  - menu actions use press edges only, so held buttons cannot leak through
//    screen transitions;
//  - connection state is tracked per frame for the disconnect handling.
//
// Uses the libdragon joypad subsystem (the controller_* API is deprecated in
// the pinned SDK).

#pragma once

#include <cstdint>

#include "game/types.hpp"

namespace blobby64::platform {

struct PadState {
    bool connected = false;
    // Held (analog/digital) state for gameplay.
    bool moveLeft = false;
    bool moveRight = false;
    bool jump = false; // A (held)
    // Press edges for this frame (menus).
    bool pressedA = false;
    bool pressedB = false;
    bool pressedStart = false;
    bool pressedUp = false;
    bool pressedDown = false;
    bool pressedLeft = false;
    bool pressedRight = false;
    bool pressedZ = false;
    bool pressedL = false;
    bool pressedR = false;
};

class InputSystem {
public:
    // Call once at boot (joypad_init is done by the caller).
    void init() noexcept;

    // Call once per frame, before consuming anything.
    void poll(bool menu, float dt) noexcept;
    void motor(int port, bool on) noexcept;
    bool rumbleAvailable() const noexcept;

    // Per-port state for this frame. port: 0-based (0 = controller port 1).
    const PadState& pad(int port) const noexcept { return mPads[port]; }

    // Take one controller's complete menu action per frame. Never combine a
    // direction from one player with a confirmation from another.
    const PadState& menuPad() const noexcept {
        for (const auto& p : mPads) {
            if (p.pressedA || p.pressedB || p.pressedStart || p.pressedUp || p.pressedDown ||
                p.pressedLeft || p.pressedRight || p.pressedL || p.pressedR) return p;
        }
        return mPads[0];
    }

    bool startPressed() const noexcept {
        for (const auto& p : mPads) if (p.pressedStart) return true;
        return false;
    }

    // Game input for a side (0 = left/P1, 1 = right/P2).
    blobby64::Input gameInput(int side) const noexcept {
        const PadState& p = mPads[side];
        return blobby64::Input{p.moveLeft, p.moveRight, p.jump};
    }

    // Any press edge on any connected controller this frame (attract-mode
    // wake-up, "any button" prompts).
    bool anyPressed() const noexcept;

    // Clear all press edges (called when a screen transition consumes them,
    // so a held button cannot act on the next screen).
    void clearEdges() noexcept;

private:
    static constexpr int kMaxPorts = 4;
    int direction[kMaxPorts]{};
    float repeat[kMaxPorts]{};
    PadState mPads[kMaxPorts];
    bool mAnyPressed = false;
};

} // namespace blobby64::platform
