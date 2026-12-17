#pragma once

#include "Types.hpp"

namespace CpuState
{
    struct Flags
    {
        Types::U8 n;
        Types::U8 z;
        Types::U8 c;
        Types::U8 v;
    };

    struct Vector
    {
        Types::U64 lo;
        Types::U64 hi;
    };

    struct PacKeys
    {
        Types::U64 apiaLo;
        Types::U64 apiaHi;
        Types::U64 apibLo;
        Types::U64 apibHi;
        Types::U64 apdaLo;
        Types::U64 apdaHi;
        Types::U64 apdbLo;
        Types::U64 apdbHi;
        Types::U64 apgaLo;
        Types::U64 apgaHi;
    };

    struct Core
    {
        Types::U64 x[31];
        Types::U64 pc;
        Types::U64 sp[4];

        Flags flags;

        Types::U8 currentEl;
        Types::U8 spSel;
        Types::U8 daif;
        Types::U8 btype;
        Types::U8 tco;
        Types::U8 pan;
        Types::U8 uao;
        Types::U8 ssbs;

        Vector v[32];

        Types::U32 fpcr;
        Types::U32 fpsr;

        PacKeys pac;

        Types::U64 instructionsRetired;
        Types::U32 exitRequest;
        Types::U32 coreIndex;

        Types::U64 elr[4];
        Types::U64 spsr[4];
        Types::U64 esr[4];
        Types::U64 far[4];
        Types::U64 vbar[4];
    };

    void Reset(Core& core, Types::U32 coreIndex);

    Types::U64 ReadGpr(const Core& core, Types::U32 n);
    void WriteGpr(Core& core, Types::U32 n, Types::U64 value);

    Types::U64 ReadGprOrSp(const Core& core, Types::U32 n);
    void WriteGprOrSp(Core& core, Types::U32 n, Types::U64 value);

    Types::U64 ReadCurrentSp(const Core& core);
    void WriteCurrentSp(Core& core, Types::U64 value);

    Types::ExceptionLevel CurrentExceptionLevel(const Core& core);

    Types::U32 PackNzcv(const Core& core);
    void UnpackNzcv(Core& core, Types::U32 nzcv);

    bool TestCondition(const Core& core, Types::U32 condition);
}
