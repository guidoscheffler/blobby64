// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#include "replay_header.hpp"

#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

using namespace blobby64;

int main() {
    Game game;
    bool active = false;
    int verified = 0;
    std::string text;
    for (int lineNumber = 1; std::getline(std::cin, text); ++lineNumber) {
        const auto marker = text.find(replay::kMarker);
        if (marker == std::string::npos) continue;
        std::istringstream line(text.substr(marker + sizeof(replay::kMarker) - 1));
        std::string type;
        line >> type;
        if (type == "BEGIN") {
            if (active) std::cerr << "Previous recording ended without END.\n";
            if (!replay::begin(line, game)) {
                std::cerr << "Invalid or unsupported recording header on line " << lineNumber
                          << ". A recording replays only on the core that made it (format "
                          << replay::kVersion << ").\n";
                return 1;
            }
            active = true;
        } else if (active && type == "RUN") {
            int count;
            unsigned bits;
            if (!(line >> count >> bits) || count < 1 ||
                count > replay::kCheckpointTicks || bits > 255) {
                std::cerr << "Invalid input run on line " << lineNumber << '\n';
                return 1;
            }
            replay::applyControls(game, bits);
            for (int i = 0; i < count; ++i) {
                if (game.match().phase() == RoundPhase::kMatchOver) {
                    std::cerr << "Input ran past match end on line " << lineNumber << '\n';
                    return 1;
                }
                game.step();
            }
        } else if (active && (type == "CHECK" || type == "END")) {
            int ticks;
            std::uint32_t hash;
            if (!(line >> ticks >> std::hex >> hash) ||
                ticks != game.match().stepCount() || hash != game.stateHash()) {
                std::cerr << "Replay mismatch on line " << lineNumber << " at tick "
                          << game.match().stepCount() << '\n';
                return 1;
            }
            if (ticks > 0) ++verified;
            if (type == "END") {
                std::cout << "Replay verified through tick " << ticks << ", score "
                          << game.match().score(kSideLeft) << '-' << game.match().score(kSideRight)
                          << '\n';
                active = false;
            }
        }
    }
    if (!verified) {
        std::cerr << "No recording with a verified tick found. Enable ISViewer file logging before Play.\n";
        return 1;
    }
    if (active) std::cerr << "Recording ended without END. Verified the available checkpoints.\n";
    return 0;
}
