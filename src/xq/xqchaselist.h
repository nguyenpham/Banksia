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

#ifndef BANKSIA_XQ_XQCHASELIST_H
#define BANKSIA_XQ_XQCHASELIST_H

#include <vector>
#include "xqchaserecord.h"

#include "xq.h"

namespace banksia {

    class XqChaseList
    {
    public:
        std::vector<XqChaseRecord> list;

        XqChaseList() { }

        XqChaseList(XqBoard& board, Side side) { build(board, side); }

        bool isEmpty() const { return list.empty(); }

        std::string toString() const;

        void sameVictims(const XqChaseList& otherChaseList);
        void subtract(const XqChaseList& otherChaseList);

        bool operator==(const XqChaseRecord& chaseRecord) const;

        bool kingPawnChases(std::vector<std::string>& comments) const;

        bool couldBeXchange() const;
        bool isThereAttack(int fromPieceIdx, int toPieceIdx) const;
        bool beingProtected(std::vector<std::string>& comments) const;

        void updatePieceIndecesAfterMove(int from, int dest);

        static bool ignoreSubverstProtection;

    private:
        void build(XqBoard& board, Side side);
    };


} // namespace banksia

#endif // BANKSIA_XQ_XQCHASELIST_H
