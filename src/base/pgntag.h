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

#ifndef BANKSIA_BASE_PGNTAG_H
#define BANKSIA_BASE_PGNTAG_H

#include <string>
#include <vector>

enum class PGNTag {
    event,
    event_date,
    event_sponsor,

    site,

    date,
    utcdate,
    time,
    utctime,

    round,

    section,
    stage,
    board,

    white_title,
    white,
    white_elo,

    black_title,
    black,
    black_elo,

    result,
    termination,

    eco,
    opening,
    variation,

    timecontrol,

    annotator,
    plycount,
    variant,

    max
};

#define TagFlag_basic 1 // of 7 basic item
#define TagFlag_noedit (1 << 1)
#define TagFlag_update (1 << 2) // chess GUI will update by its values
#define TagFlag_db (1 << 3) // OCGDB-db could auto update value

class PGNTagRecord
{
public:
    PGNTag tag;
    std::string name;
    int prop;
};

class PGNTagValue
{
public:
    PGNTagValue() { }
    PGNTagValue(PGNTag tag, const std::string& string = "") : tag(tag), string(string) { }

    PGNTag tag;
    std::string string;
};


extern const std::vector<PGNTagRecord> pgnTagRecordVec;

#endif // BANKSIA_BASE_PGNTAG_H
