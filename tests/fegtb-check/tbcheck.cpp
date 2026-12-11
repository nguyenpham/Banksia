// Prober test: reads tbsample's output (scored by Felicity EGTB's own prober) and
// probes every position and every child again with the prober linked into this program.
#include <fstream>
#include <iostream>
#include <sstream>
#include "fegtb/fegtbdb.h"
#include "fegtb/fegtbkey.h"
using namespace fegtb;
using namespace banksia;
int main(int argc, char* argv[])
{
    if (argc < 3) return 1;
    EgtbKey::initOnce();
    EgtbDb db;
    auto mode = argc > 3 && std::string(argv[3]) == "all" ? EgtbMemMode::all : EgtbMemMode::tiny;
    db.preload(argv[1], mode, EgtbLoadMode::onrequest);
    std::ifstream in(argv[2]);
    std::string line;
    long lines = 0, bad = 0, invalid = 0, children = 0;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string p;
        while (std::getline(ss, p, '|')) f.push_back(p);
        if (f.size() < 3) continue; /// "name | fen | score" alone: the position only, no moves
        auto trim = [](std::string s) { s.erase(0, s.find_first_not_of(' ')); s.erase(s.find_last_not_of(' ') + 1); return s; };
        auto fen = trim(f[1]);
        EgtbBoard board;
        board.setFen(fen);
        lines++;
        if (!board.isValid()) { if (invalid++ < 3) std::cerr << "invalid: " << fen << "\n"; continue; }
        auto side = board.side, xside = BoardCore::getXSide(side);
        auto score = db.getScore(board, side);
        if (std::to_string(score) != trim(f[2])) { if (bad++ < 10) std::cerr << "root " << fen << " " << score << " vs " << f[2] << "\n"; }
        if (f.size() < 4) continue;
        std::map<std::string, std::string> want;
        std::stringstream ms(f[3]);
        while (ms >> p) { auto c = p.find(':'); want[p.substr(0, c)] = p.substr(c + 1); }
        Hist hist;
        for (auto&& move : board.gen(side)) {
            board.make(move, hist);
            if (!board.isIncheck(side)) {
                int s;
                if (!hist.cap.isEmpty() && board.pieceList_isDraw()) s = EGTB_SCORE_DRAW;
                else { s = db.getScore(board, xside); s = s <= EGTB_SCORE_MATE ? -s : s; }
                auto k = std::to_string(move.from) + "-" + std::to_string(move.dest);
                children++;
                if (want[k] != std::to_string(s)) { if (bad++ < 10) std::cerr << "child " << fen << " " << k << " " << s << " vs " << want[k] << "\n"; }
            }
            board.takeBack(hist);
        }
    }
    std::cout << "positions " << lines << ", children " << children << ", invalid " << invalid << ", mismatches " << bad << std::endl;
    return bad || invalid ? 1 : 0;
}
