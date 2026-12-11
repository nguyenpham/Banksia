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

#include <sstream>
#include <iostream>

#include "xqchaserecord.h"

namespace banksia {


    XqChaseRecord::XqChaseRecord(Piece _attacker, int _attackerPos, Piece _victim, int _victimPos,
                                 bool _beProtected)
        : attacker(_attacker),
          victim(_victim),
          attackerPos(_attackerPos),
          victimPos(_victimPos),
          beProtected(_beProtected)
    {
        assert(_attackerPos >= 0 && _attackerPos < 90);
        assert(_victimPos >= 0 && _victimPos < 90);
    }

    bool XqChaseRecord::isValid() const
    {
        return !attacker.isEmpty() && !victim.isEmpty() && victim.type != KING && attackerPos != victimPos
                ;
    }

    std::string XqChaseRecord::toString() const
    {
        std::ostringstream stringStream;
        banksia::Piece a(attacker.type, attacker.side);
        banksia::Piece v(victim.type, victim.side);
        stringStream << banksia::XqBoard::piece2String(a) << "(" << attacker.idx << ") -> ";
        stringStream << banksia::XqBoard::piece2String(v) << "(" << victim.idx << ") "
                     << (beProtected ? "*" : "");
        return stringStream.str();
    }

    bool XqChaseRecord::operator==(const XqChaseRecord& chaseRecord) const
    {
        return attacker.idx == chaseRecord.attacker.idx && victim.idx == chaseRecord.victim.idx
               && beProtected == chaseRecord.beProtected;
    }

    bool XqChaseRecord::updatePieceIndecesAfterMove(int from, int dest)
    {
        (void)dest;
        (void)from;
        return false;
    }


}
