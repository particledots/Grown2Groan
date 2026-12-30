// Groan engine: the 16 bytebeat equations.
//
// Equations 1 to 4 come from the Ornament & Crime firmware (github.com/mxmxmx/O_C, software/o_c_REV/peaks_bytebeat.cpp),
// repaired so that every knob does something over its whole travel and none falls silent. That file's notice:
//
//   Copyright 2015, 2013 Tim Churches, Olivier Gillet
//
//   Author: Tim Churches (tim.churches@gmail.com)
//   Loosely based on Peaks unbuffered processor code by: Olivier Gillet (Mutable Instruments)
//   Byte beat equations: as indicated in the body of the code below.
//
//   Permission is hereby granted, free of charge, to any person obtaining a copy
//   of this software and associated documentation files (the "Software"), to deal
//   in the Software without restriction, including without limitation the rights
//   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
//   copies of the Software, and to permit persons to whom the Software is
//   furnished to do so, subject to the following conditions:
//
//   The above copyright notice and this permission notice shall be included in
//   all copies or substantial portions of the Software.
//
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
//   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
//   THE SOFTWARE.
//
// The other twelve equations of that file are NOT used here: it credits eleven to Equation Composer, whose own code is
// under the GPL, and the twelfth is BitWiz's (which also came by way of Equation Composer).
// Equations 5 to 16 are original. They keep running counters instead of multiplying the clock, so turning a knob bends
// the pitch or speed smoothly instead of making the tone jump.

#pragma once
#include <cstdint>

namespace groan
{
    struct EqState
    {
        static constexpr uint32_t kStart = 1u << 19;     // where every start begins: the slow parts are already moving
        uint32_t t = kStart;                             // the clock
        uint32_t last = 13;                              // the last result (for the one equation that feeds back)
        uint64_t c[6] = {};                              // running counters, 12 fractional bits
        uint32_t m[2] = {};                              // ramps that wrap at a set length
    };

    // One tick of equation e (0 .. 15) with its three numbers (0 .. 255): -1 .. +1.
    float tick (int e, EqState& s, uint32_t a0, uint32_t a1, uint32_t a2);

    const char* equationName (int e);
} // namespace groan
