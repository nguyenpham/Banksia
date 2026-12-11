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

#include <algorithm>
#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

#include "perft.h"
#include "comm.h"
#include "game/game.h"

namespace banksia {

    namespace {

        /// The recursion. `board` is scratch: every move made here is taken
        /// back before returning.
        std::uint64_t perftRec(BoardCore* board, int depth)
        {
            std::vector<MoveFull> moves;
            board->_genLegalOnly(moves, board->side);

            /// Bulk counting at the last ply. The moves at depth 1 are the
            /// leaves, so there is nothing to learn from making them -- and for
            /// jieqi this is where most of the tree is, a covered man's move
            /// being one leaf per type still in the bag.
            if (depth <= 1) {
                return moves.size();
            }

            std::uint64_t n = 0;
            for (auto&& m : moves) {
                /// The one-argument _make() is the one that flips the side to
                /// move; _make(move, hist) does not, and _genLegalOnly() can use
                /// it precisely because it only asks whether the mover is left
                /// in check, which does not depend on whose turn it is.
                board->_make(m);
                n += perftRec(board, depth - 1);
                board->_takeBack();
            }
            return n;
        }

    } // namespace

    std::uint64_t runPerft(int depth, const std::string& fen, int threads, bool divide)
    {
        if (depth < 1) {
            std::cerr << "perft: depth must be at least 1" << std::endl;
            return 0;
        }

        auto variantName = chessVariant2String(chessVariant);

        /// The start position is settled once, here. Left to each board, an empty
        /// FEN let a chess960 board draw a random start (ChessBoard960::_newGame),
        /// so every thread counted from a different position than the root's moves
        /// came from, and the run crashed; it also never repeated. Without -perft-fen
        /// a variant starts from its origin position -- for chess960 the standard one,
        /// position 518 of the 960.
        const auto startFen = fen.empty() ? getOriginFen(chessVariant) : fen;

        /// One board per thread, each an independent copy: Banksia's board
        /// carries a piece list and a hash key that _make() updates in place,
        /// so two threads cannot share one.
        auto makeBoard = [&]() -> BoardCore* {
            auto* b = Game::createBoard(chessVariant);
            if (b) {
                b->newGame(startFen);
            }
            return b;
        };

        auto* root = makeBoard();
        if (!root || !root->isValid()) {
            std::cerr << "perft: cannot set up the position" << std::endl;
            delete root;
            return 0;
        }

        std::vector<MoveFull> rootMoves;
        root->_genLegalOnly(rootMoves, root->side);

        /// Alphabetical, so a divide listing can be diffed against another
        /// engine's without sorting either by hand.
        std::sort(rootMoves.begin(), rootMoves.end(), [&](const MoveFull& a, const MoveFull& b) {
            return root->toString_coordinate(a, moveFormat)
                 < root->toString_coordinate(b, moveFormat);
        });

        std::cout << "perft " << depth << "  variant " << variantName
                  << "  root moves " << rootMoves.size()
                  << "  threads " << threads << std::endl;

        auto start = std::chrono::steady_clock::now();

        std::vector<std::uint64_t> counts(rootMoves.size(), 0);

        if (depth == 1) {
            std::fill(counts.begin(), counts.end(), 1);
        }
        else {
            std::atomic<size_t> next{0};
            auto worker = [&]() {
                auto* b = makeBoard();
                if (!b) return;
                for (;;) {
                    auto i = next.fetch_add(1);
                    if (i >= rootMoves.size()) break;

                    /// Rebuild rather than take back to the root: a take-back
                    /// chain shared with other threads would need locking, and
                    /// the setup cost is paid once per root move.
                    b->newGame(startFen);
                    b->_make(rootMoves[i]);
                    counts[i] = perftRec(b, depth - 1);
                    b->_takeBack();
                }
                delete b;
            };

            auto n = std::max(1, std::min(threads, int(rootMoves.size())));
            std::vector<std::thread> pool;
            for (auto i = 1; i < n; i++) pool.emplace_back(worker);
            worker();
            for (auto&& t : pool) t.join();
        }

        std::uint64_t total = 0;
        for (size_t i = 0; i < rootMoves.size(); i++) {
            total += counts[i];
            if (divide) {
                std::cout << root->toString_coordinate(rootMoves[i], moveFormat) << ": "
                          << counts[i] << std::endl;
            }
        }

        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now() - start).count();

        std::cout << "nodes " << total << "  time " << ms << " ms";
        if (ms > 0) {
            std::cout << "  " << (total * 1000 / std::uint64_t(ms)) << " nodes/s";
        }
        std::cout << std::endl;

        delete root;
        return total;
    }

} // namespace banksia
