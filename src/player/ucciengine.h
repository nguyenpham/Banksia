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

#ifndef BANKSIA_PLAYER_UCCIENGINE_H
#define BANKSIA_PLAYER_UCCIENGINE_H

#include "uciengine.h"

namespace banksia {

    class UcciEngine : public UciEngine
    {
    public:
        UcciEngine();
        UcciEngine(const Config& config);

        virtual ~UcciEngine() { stopProcess(); }

        virtual const char* className() const override { return "UcciEngine"; }

        virtual const std::vector<std::string>& protocolVector() const override;

        /// UCCI engines are given the FEN, never "startpos"; see
        /// BoardCore::getUciPositionString().
        virtual std::string getPositionString(const Move& ponderMove) const override;

    private:
        void setupData();
    };

} // namespace banksia

#endif /* BANKSIA_PLAYER_UCCIENGINE_H */
