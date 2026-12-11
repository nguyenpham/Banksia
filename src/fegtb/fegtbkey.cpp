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

#include <algorithm>

#include "fegtbkey.h"

namespace fegtb {
    EgtbKey egtbKey;

    int bSearch(const int* array, int sz, int key)
    {
        auto i = 0, j = sz - 1;

        while (i <= j) {
            int idx = (i + j) / 2;
            if (key == array[idx]) {
                return idx;
            }
            if (key < array[idx])
                j = idx - 1;
            else
                i = idx + 1;
        }

        return -1;
    }

    void sort_tbkeys(int* tbkeys, int sz)
    {
        /// std::sort, not std::qsort with a subtracting comparator: `*x - *y`
        /// overflows for keys far apart in sign, and qsort's indirect call
        /// through a function pointer cannot be inlined for arrays this small.
        std::sort(tbkeys, tbkeys + sz);
    }
} // namespace

using namespace fegtb;

EgtbKey::EgtbKey() { }
