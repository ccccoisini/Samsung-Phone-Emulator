#pragma once

#include "Ir3Isa.hpp"
#include "Types.hpp"

#include <vector>

namespace Ir3
{
    static constexpr Types::U32 MAX_LANES = 64u;
    static constexpr Types::U32 FULL_COMPONENTS = 256u;
    static constexpr Types::U32 COMPONENT_SLACK = 16u;
    static constexpr Types::U32 HALF_COMPONENTS = 512u;
    static constexpr Types::U32 SHARED_FIRST_COMPONENT = 192u;
    static constexpr Types::U32 MAX_ALIASES = 16u;
    static constexpr Types::U32 RT_ALIAS_SLOTS = 32u;
    static constexpr Types::U32 SAMPLE_SRC_COMPONENTS = 4u;
    static constexpr Types::U32 VARYING_WORDS = 3u;
    static constexpr Types::U32 DEFAULT_STEP_LIMIT = 1u << 20;
    static constexpr Types::U32 HALF_LIMIT = 256u;
    static constexpr Types::U32 SHARED_LAST_COMPONENT = 223u;
    static constexpr Types::U32 NO_TARGET = 0xffffffffu;
    static constexpr Types::U32 CONST_LIMIT_ALL = 0xffffffffu;
    static constexpr Types::U32 CONST_VECTOR_SLACK = 4u;

    static constexpr Types::U8 OPERAND_NONE = 0u;
    static constexpr Types::U8 OPERAND_FULL = 1u;
    static constexpr Types::U8 OPERAND_HALF = 2u;
    static constexpr Types::U8 OPERAND_CONST = 3u;
    static constexpr Types::U8 OPERAND_CONST_HALF_F = 4u;
    static constexpr Types::U8 OPERAND_CONST_HALF_I = 5u;
    static constexpr Types::U8 OPERAND_IMM = 6u;
    static constexpr Types::U8 OPERAND_REL_FULL = 7u;
    static constexpr Types::U8 OPERAND_REL_HALF = 8u;
    static constexpr Types::U8 OPERAND_REL_CONST = 9u;
    static constexpr Types::U8 OPERAND_REL_CONST_HALF_F = 10u;
    static constexpr Types::U8 OPERAND_REL_CONST_HALF_I = 11u;
    static constexpr Types::U8 OPERAND_P0 = 12u;
    static constexpr Types::U8 OPERAND_A0 = 13u;
    static constexpr Types::U8 OPERAND_A1 = 14u;

    static constexpr Types::U8 OPERAND_FLAG_NEG = 1u;
    static constexpr Types::U8 OPERAND_FLAG_ABS = 2u;
    static constexpr Types::U8 OPERAND_FLAG_INC = 4u;

    static constexpr Types::U8 INST_FLAG_SAT = 1u;
    static constexpr Types::U8 INST_FLAG_EI = 2u;
    static constexpr Types::U8 INST_FLAG_FULL = 4u;
    static constexpr Types::U8 INST_FLAG_INV1 = 8u;
    static constexpr Types::U8 INST_FLAG_INV2 = 16u;
    static constexpr Types::U8 INST_FLAG_SIGNED = 32u;
    static constexpr Types::U8 INST_FLAG_LATCH = 64u;

    enum class Status : Types::U8
    {
        Ok = 0,
        Unimplemented,
        InvalidInstruction,
        StepLimit,
        CallbackFailed,
        OutOfRange,
        BadArgument
    };

    enum class LaneState : Types::U8
    {
        Idle = 0,
        Running,
        Ended,
        Killed
    };

    struct SampleRequest
    {
        Ir3Isa::Op op;
        const Ir3Isa::Instr* instr;
        Types::U32 laneCount;
        Types::U64 laneMask;
        Types::U32 type;
        Types::U32 wrmask;
        bool bindless;
        Types::U32 base;
        Types::U32 texIndex;
        Types::U32 sampIndex;
        bool indirect;
        bool usesA1;
        bool srcHalf;
        Types::U32 src1Count;
        Types::U32 src2Count;
        Types::U32 src1[SAMPLE_SRC_COMPONENTS][MAX_LANES];
        Types::U32 src2[SAMPLE_SRC_COMPONENTS][MAX_LANES];
        Types::U32 indirectValue[MAX_LANES];
        Types::U32 a1[MAX_LANES];
        Types::U32 immOffset;
    };

    struct SampleResult
    {
        Types::U32 value[4][MAX_LANES];
    };

    struct ImageAccess
    {
        Ir3Isa::Op op;
        bool typed;
        bool bindless;
        Types::U32 base;
        Types::U32 index;
        Types::U32 dimensions;
        Types::U32 components;
        Types::U32 type;
        Types::U32 coords[4];
        Types::U32 values[4];
    };

    struct Callbacks
    {
        void* opaque;
        bool (*sample)(void* opaque, const SampleRequest& request, SampleResult& result);
        bool (*image)(void* opaque, ImageAccess& access);
        bool (*readUbo)(void* opaque, bool bindless, Types::U32 base, Types::U32 index, Types::U32 byteOffset, Types::U32* out,
                        Types::U32 dwords);
        bool (*readGlobal)(void* opaque, Types::U64 iova, void* out, Types::U32 bytes);
        bool (*writeGlobal)(void* opaque, Types::U64 iova, const void* data, Types::U32 bytes);
    };

    struct Environment
    {
        Types::U32* consts;
        Types::U32 constCount;
        const Types::U32* varyings;
        Types::U32 varyingCount;
        Types::U8* localMemory;
        Types::U32 localSize;
        Types::U8* privateMemory;
        Types::U32 privateStride;
        Types::U32 stepLimit;
        Types::U32 booleanCfMask;
        bool skipPreamble;
        bool preambleOnly;
        bool yieldAtBarrier;
        Callbacks callbacks;
    };

    struct Operand
    {
        Types::U8 kind;
        Types::U8 flags;
        Types::U16 index;
        Types::U32 value;
    };

    struct Inst
    {
        Types::U16 exec;
        Types::U8 repeat;
        Types::U8 flags;
        Types::U8 srcType;
        Types::U8 dstType;
        Types::U8 round;
        Types::U8 cond;
        Types::U32 target;
        Operand dst;
        Operand src[3];
        const char* reason;
    };

    struct Program
    {
        Types::U32 gen;
        bool mergedRegs;
        std::vector<Ir3Isa::Instr> decoded;
        std::vector<Inst> code;
        Types::U32 firstUnsupported;
        const char* firstUnsupportedReason;
        Types::U32 fullComponents;
        bool writesConsts;
        Types::U32 constLimit;
    };

    struct AliasEntry
    {
        Types::U16 component;
        bool half;
        Types::U32 value[MAX_LANES];
    };

    struct Group
    {
        Types::U32 laneCount;
        bool mergedRegs;
        std::vector<Types::U32> regs;
        std::vector<Types::U16> halfRegs;
        Types::U16 a0[MAX_LANES];
        Types::U16 a1[MAX_LANES];
        Types::U8 p0[4][MAX_LANES];
        Types::U32 pc[MAX_LANES];
        LaneState state[MAX_LANES];
        Types::U8 predMask[MAX_LANES];
        Types::U8 predMode;
        Types::U32 aliasCount;
        AliasEntry aliases[MAX_ALIASES];
        bool rtAliasValid[RT_ALIAS_SLOTS];
        Types::U32 rtAliasValue[RT_ALIAS_SLOTS];
        SampleRequest sampleRequest;
        SampleResult sampleResult;
    };

    struct Result
    {
        Status status;
        Types::U32 pc;
        Ir3Isa::Op op;
        const char* reason;
        Types::U64 steps;
        Types::U64 laneInstructions;
        Types::U64 killedMask;
        bool barrier;
    };

    bool Load(const Types::U32* dwords, Types::U32 dwordCount, Types::U32 gen, bool mergedRegs, Program& out);
    void InitGroup(Group& group, Types::U32 laneCount, bool mergedRegs, Types::U32 fullComponents = FULL_COMPONENTS);
    void SetFull(Group& group, Types::U32 lane, Types::U32 component, Types::U32 value);
    Types::U32 GetFull(const Group& group, Types::U32 lane, Types::U32 component);
    void SetHalf(Group& group, Types::U32 lane, Types::U32 halfComponent, Types::U16 value);
    Types::U16 GetHalf(const Group& group, Types::U32 lane, Types::U32 halfComponent);
    bool GetPredicate(const Group& group, Types::U32 lane, Types::U32 component);
    Result Run(const Program& program, Group& group, Environment& environment);
    const char* StatusName(Status status);
    Types::U32 FloatToHalf(float value, Types::U32 roundMode, bool flushDenormals);
    float HalfToFloat(Types::U32 bits);
}
