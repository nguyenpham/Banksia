/*
 This file is part of Banksia, a chess and xiangqi tournament manager.

 Copyright (c) 2019-2026 Nguyen Hong Pham (github@nguyenpham)

 Banksia is free software: you can redistribute it and/or modify it under the
 terms of the GNU General Public License as published by the Free Software
 Foundation, either version 3 of the License, or (at your option) any later
 version.

 Banksia is distributed in the hope that it will be useful, but WITHOUT ANY
 WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR
 A PARTICULAR PURPOSE. See the GNU General Public License for more details.

 You should have received a copy of the GNU General Public License along with
 this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef BANKSIA_PLAYER_JSONENGINE_H
#define BANKSIA_PLAYER_JSONENGINE_H

#include <stdio.h>

#include <atomic>
#include <mutex>
#include <string>

#include "engine.h"
#include "uciengine.h"
#include "wbengine.h"

#ifdef _XIANGQI_
#include "ucciengine.h"
#endif

namespace banksia {

    class JsonEngine
    {
    private:
        enum class JsonEngineState { none, working, done };

    public:
        JsonEngine();
        JsonEngine(const Config& config);
        virtual ~JsonEngine();

        void kickStart(std::function<void(Config* config)> taskComplete);
        void tickWork(); /// override;

        bool isFinished()
        {
            if (jsonstate != JsonEngineState::done) {
                return false;
            }

            return finishing.expired();
        }

        std::string getName() const { return config.name; }

    private:
        void completed(Config* config);
        void setupEngine();

        /// Probed as UCI, the program answered as a WinBoard engine does (reader thread sets it)
        void observeWbAnswer(const std::string& line);
        void tryNextProtocol();
        std::atomic<bool> wbAnswerSeen { false };

#ifdef _XIANGQI_
        /// Xiangqi engines do not agree on how to name a square. Almost all
        /// number the ranks 0-9, but Fairy-Stockfish numbers them 1-10, so the
        /// standard first pawn push is "c3c4" to one and "c4c5" to the other.
        ///
        /// An engine given a move it cannot parse SILENTLY IGNORES IT -- it
        /// does not complain -- so guessing wrong does not fail loudly. It
        /// makes the engine play a legal move from a position several plies
        /// stale, which is indistinguishable from a weak engine and quietly
        /// ruins any strength measurement. So detect it instead of guessing:
        /// play one move and ask the engine who is to move.
        ///
        /// Preferred route is the `d` command, which prints a FEN. Engines
        /// without it (ElephantEye) fall back to a depth-1 search: Black's men
        /// start on ranks 5-9 in either numbering, so a reply from there means
        /// our move was accepted.
        enum class NotationProbe { none, sentRank0, sentRank1, searchRank0, searchRank1,
                                  charStd, charSet2, done };

        /// Returns true when the probe has finished (successfully or not).
        bool probeNotation();
        void observeProbeLine(const std::string& line);

        NotationProbe notationProbe = NotationProbe::none;
        Deadline probeDeadline;

        /// Written by the engine's reader thread, read by the tick thread.
        std::atomic<bool> probeCapturing { false };
        std::mutex probeMutex;
        std::string probeFenLine, probeBestmoveLine;

        /// The rank probe learns whether the engine answers `d`; the charset
        /// probe reuses that rather than paying for a search it does not need.
        bool probeHasDisplay = false;
        bool charsetProbeSent = false;
#endif

        bool needKickstart = true;

        JsonEngineState jsonstate = JsonEngineState::none;
        Protocol originalProtocol;
        GameTimeController gameTimeController;

        Config config;

        std::function<void(Config* config)> taskComplete = nullptr;

        static constexpr std::chrono::milliseconds test_period { 12000 };
        [[maybe_unused]] static constexpr std::chrono::milliseconds test_period_wb { 25000 };
        Deadline testDeadline;
        int tryNum = 3; /// 4 x 12s -> 48s
        bool silentExtended = false; ///< the one extra period of a silent program (tickWork)

        /// Armed when the engine is done, so isFinished() reports true a
        /// moment later and JsonMaker can drop it. It replaced a
        /// `tick_finishing_period` countdown but was never armed, and
        /// Deadline::expired() is false while unarmed -- so isFinished() could
        /// never return true, the engine was never removed from
        /// JsonMaker::workingEngineVec, and every -u run sat until the 5-minute
        /// idle watchdog fired. Detection itself took about two seconds.
        static constexpr std::chrono::milliseconds finishing_period { 1000 };
        Deadline finishing;

        Engine* engine = nullptr;

#ifdef _XIANGQI_
        UcciEngine ucciEngine;
#endif
        UciEngine uciEngine;
        WbEngine wbEngine;
    };

} // namespace banksia

#endif /* BANKSIA_PLAYER_JSONENGINE_H */
