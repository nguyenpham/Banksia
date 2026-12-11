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

#ifndef BANKSIA_XQ_XQCHASERECORD_H
#define BANKSIA_XQ_XQCHASERECORD_H

#include "xq.h"

namespace banksia {

    class XqChaseRecord
    {
    public:
        Piece attacker, victim;
        int attackerPos, victimPos;
        bool beProtected;

        XqChaseRecord(Piece _attacker, int _attackerPos, Piece _victim, int _victimPos, bool _beProtected);
        bool isValid() const;

        std::string toString() const;

        bool operator==(const XqChaseRecord& chaseRecord) const;
        bool updatePieceIndecesAfterMove(int from, int dest);
    };

} // namespace banksia

#endif // BANKSIA_XQ_XQCHASERECORD_H
