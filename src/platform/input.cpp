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

#include "input.h"

#include <libdragon.h>

namespace blobby64::platform {

namespace {
// The N64 stick reads up to ±90. Require a reading beyond ±30 to move.
constexpr int kStickDeadZone = 30;
} // namespace

void InputSystem::init() noexcept {
    for (int i = 0; i < kMaxPorts; ++i) {
        mPads[i] = PadState{};
    }
    mAnyPressed = false;
}

void InputSystem::motor(int port, bool on) noexcept {
    const auto p = static_cast<joypad_port_t>(port);
    if (mPads[port].connected && joypad_get_rumble_supported(p) &&
        joypad_get_rumble_active(p) != on) joypad_set_rumble_active(p, on);
}

bool InputSystem::rumbleAvailable() const noexcept {
    for (int port = 0; port < kMaxPorts; ++port) {
        if (mPads[port].connected && joypad_get_rumble_supported(static_cast<joypad_port_t>(port)))
            return true;
    }
    return false;
}

void InputSystem::poll(bool menu, float dt) noexcept {
    joypad_poll();
    mAnyPressed = false;
    for (int port = 0; port < kMaxPorts; ++port) {
        PadState& p = mPads[port];
        p.connected = joypad_is_connected(static_cast<joypad_port_t>(port));
        if (!p.connected) {
            direction[port] = 0;
            p.moveLeft = p.moveRight = p.jump = false;
            p.pressedA = p.pressedB = p.pressedStart = false;
            p.pressedUp = p.pressedDown = p.pressedLeft = p.pressedRight = false;
            p.pressedZ = p.pressedL = p.pressedR = false;
            continue;
        }

        joypad_inputs_t in = joypad_get_inputs(static_cast<joypad_port_t>(port));
        joypad_buttons_t btn = in.btn;

        // Gameplay uses the D-pad or stick.
        p.moveLeft = btn.d_left || in.stick_x < -kStickDeadZone;
        p.moveRight = btn.d_right || in.stick_x > kStickDeadZone;
        p.jump = btn.a;

        // Menu edges: press transitions only, so held buttons cannot leak
        // through screen transitions.
        joypad_buttons_t pb = joypad_get_buttons_pressed(static_cast<joypad_port_t>(port));
        p.pressedA = pb.a;
        p.pressedB = pb.b;
        p.pressedStart = pb.start;
        p.pressedUp = pb.d_up;
        p.pressedDown = pb.d_down;
        p.pressedLeft = pb.d_left;
        p.pressedRight = pb.d_right;
        p.pressedZ = pb.z;
        p.pressedL = pb.l;
        p.pressedR = pb.r;

        // Dominant axis with hysteresis. Only physical edges wake attract mode.
        int x = in.stick_x, y = in.stick_y;
        int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
        int threshold = direction[port] ? 22 : 42;
        int dir = btn.d_up ? 1 : btn.d_down ? 2 : btn.d_left ? 3 : btn.d_right ? 4 :
            ay >= ax && ay > threshold ? (y>0 ? 1:2) : ax > threshold ? (x<0 ? 3:4) : 0;
        bool edge = dir && dir != direction[port];
        direction[port] = dir;
        if (edge || !menu) repeat[port] = .35f;
        else repeat[port] -= dt;
        if (menu && dir && (edge || repeat[port] <= 0)) {
            if (!edge) repeat[port] = .10f;
            p.pressedUp = dir==1;
            p.pressedDown = dir==2;
            p.pressedLeft = dir==3;
            p.pressedRight = dir==4;
        }
        if (pb.c_up || pb.c_down || pb.c_left || pb.c_right || p.pressedA || p.pressedB || p.pressedStart || p.pressedUp || p.pressedDown ||
            p.pressedLeft || p.pressedRight || p.pressedZ || p.pressedL || p.pressedR) {
            mAnyPressed = true;
        }
    }
}

bool InputSystem::anyPressed() const noexcept { return mAnyPressed; }

void InputSystem::clearEdges() noexcept {
    for (int i = 0; i < kMaxPorts; ++i) {
        PadState& p = mPads[i];
        p.pressedA = p.pressedB = p.pressedStart = false;
        p.pressedUp = p.pressedDown = p.pressedLeft = p.pressedRight = false;
        p.pressedZ = p.pressedL = p.pressedR = false;
    }
    mAnyPressed = false;
}

} // namespace blobby64::platform
