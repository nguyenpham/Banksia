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

#ifndef BANKSIA_XQ_XQCHASEJUDGE_H
#define BANKSIA_XQ_XQCHASEJUDGE_H

#include <vector>
#include <string>

#include "xqchaselist.h"
#include "xq.h"

namespace banksia {

#define DRAW_LEN (60 * 2)

    class XqChaseJudge
    {
    public:
        static Result evaluate(XqBoard& board, int repeatLen);


#ifdef _XQ_TESTRULES_
        /// Runs working.pgn and the 108-position AsiaRule.pgn suite through
        /// board.rule(), prints a summary, and returns the failure count (0
        /// means everything passed) so a caller can fold it into an overall
        /// self-test exit code.
        static int testRules();

    private:
        static int testRulesFile(const std::string& name);
        static bool testRules(const std::string& path);
        static bool testRules(const std::vector<std::string>& contentVec);

#endif

    private:
        static bool perpetual_check(const XqBoard& board, XqBoard& tmpBoard, int repeatLen, Result&);

        /*
     * Full chase lists for two sides
     */
        XqChaseList* chaseList[DRAW_LEN + 1][2];
        XqChaseList* fullAtkList[DRAW_LEN + 1][2];

        /*
     * Fiel chase list
     */

        /*
     * Working chase list
     */
        XqChaseList workingChaseList[2];

        std::string toString() const;

        Result ruleRepetition(const XqBoard& board, XqBoard& tmpBoard, int repeatLen);
        Result evaluate();

        bool areAllChasesLegal(int attackerSd, std::vector<std::string>& comments) const;
    };


} // namespace banksia

#endif // BANKSIA_XQ_XQCHASEJUDGE_H
