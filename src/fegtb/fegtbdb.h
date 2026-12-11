/**
 This file is part of Felicity Egtb, distributed under MIT license.

 Copyright (c) 2019-2026 Nguyen Hong Pham (github@nguyenpham)

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.
 */

#ifndef FEGTB_FEGTBDB_H
#define FEGTB_FEGTBDB_H

#include <vector>
#include <map>
#include <unordered_map>
#include <string>

#include "fegtb.h"
#include "fegtbfile.h"

namespace fegtb {

    class EgtbFile;

    class EgtbDb
    {
    protected:
        std::vector<std::string> folders;
        std::map<std::string, EgtbFile*> nameMap;
        /// The same files by materialSign(): finding the file of a board without building its name
        std::unordered_map<u64, EgtbFile*> signMap;

    public:
        std::vector<EgtbFile*> egtbFileVec;

        EgtbDb();
        ~EgtbDb();

        /// Call it to release memory
        void removeAllProbedBuffers();

        int getSize() const { return (int)egtbFileVec.size(); }

        /// Folders and files
        void setFolders(const std::vector<std::string>& folders);
        void addFolders(const std::string& folderName);

        void preload(EgtbMemMode egtbMemMode = EgtbMemMode::tiny,
                     EgtbLoadMode loadMode = EgtbLoadMode::onrequest);
        void preload(const std::string& folder, EgtbMemMode egtbMemMode,
                     EgtbLoadMode loadMode = EgtbLoadMode::onrequest);

        /// Scores. Chess: a board with an en passant square gets the en passant captures searched
        /// (getScoreEnpassant); getScoreAndIdx reads the file only and ignores that square. An endgame
        /// with one side's file only (the one-side cut) has the other side's
        /// scores rebuilt by getScoreOnePly, in getScoreAndIdx, so every caller works with both sets
        int getScore(EgtbBoard& board, banksia::Side side);
#ifdef _FELICITY_CHESS_
        int getScoreEnpassant(EgtbBoard& board, banksia::Side side);
        /// the en passant captures of `side` alone, and how to combine them with a stored score
        int getScoreEnpassantCaptures(EgtbBoard& board, banksia::Side side, int& epCnt, int& otherCnt);
        static int combineEnpassant(int stored, int best, int epCnt, int otherCnt);
#endif
        int getScore(EgtbBoard& board);
        std::pair<int, i64> getScoreAndIdx(EgtbBoard& board, banksia::Side side);

        i64 getKey(EgtbBoard& board);

        /// Probe (for getting the line of moves to win
        int probe(EgtbBoard& board, std::vector<banksia::MoveFull>& moveList);
        int probe(const std::string& fenString, std::vector<banksia::MoveFull>& moveList);

        int probeByChildren(EgtbBoard& board, banksia::Side, EgtbFile* mainEgtbFile, bool rule120 = true,
                            bool debugging = false);

        EgtbFile* getEgtbFile(const std::string& name);
        virtual EgtbFile* getEgtbFile(const banksia::BoardCore& board) const;

        void closeAll();

        std::pair<banksia::Result, std::vector<banksia::Move>> getBestLine(const std::string& fen);

        std::pair<banksia::Result, std::vector<banksia::Move>> getBestLine(EgtbBoard&);
#ifdef _FELICITY_XQ_
        /// xiangqi, perpetual values and the 60-move rule; report: a summary of the line
        std::pair<banksia::Result, std::vector<banksia::Move>> getBestLineXq(const std::string& fen);
        std::pair<banksia::Result, std::vector<banksia::Move>> getBestLineXq(EgtbBoard&, std::string& report, int startQuiet,
                                                                             i64 probeBudget = 0, int quietLimit = 120);
#endif

    protected:
        std::pair<banksia::Result, std::vector<banksia::Move>> getBestLine(EgtbBoard&,
                                                                           banksia::ResultType rootResultType,
                                                                           std::unordered_map<i64, int>&,
                                                                           int quietCnt);

        static std::string getEgtbFileName(const banksia::BoardCore& board);

        /// 4 bits per side and piece type: the count of that type (the King included). Names and
        /// boards with the same material, Whites and Blacks, have the same signature
        static u64 materialSign(const banksia::BoardCore& board);
        static u64 materialSign(const std::string& whiteBlackName);

        void addEgtbFile(EgtbFile* egtbFile);
        bool verifyEgtbFileSides() const;

    public:
        /// Reconstruct a position's score by a 1-ply search that only ever needs the OTHER side's data -
        /// the primitive a Syzygy/Lomonosov-style "one-side cut" needs. Returns MISSING when a
        /// child cannot be probed, ILLEGAL when the side not to move is in check.
        int getScoreOnePly(EgtbBoard& board, banksia::Side side);
    };

} //namespace fegtb

#endif
