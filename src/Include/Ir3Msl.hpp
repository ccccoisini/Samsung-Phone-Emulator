#pragma once

#include "Ir3.hpp"
#include "Types.hpp"

#include <string>

namespace Ir3Msl
{
    static constexpr Types::U32 FLOW_P0 = 0u;
    static constexpr Types::U32 FLOW_A0 = 4u;
    static constexpr Types::U32 FLOW_A1 = 5u;
    static constexpr Types::U32 FLOW_STATUS = 6u;
    static constexpr Types::U32 FLOW_STATE = 7u;
    static constexpr Types::U32 FLOW_FAILED_PC = 8u;
    static constexpr Types::U32 FLOW_WORDS = 12u;

    static constexpr Types::U32 STATE_RUNNING = 0u;
    static constexpr Types::U32 STATE_ENDED = 1u;
    static constexpr Types::U32 STATE_KILLED = 2u;

    static constexpr Types::U32 PARAM_CONST_COUNT = 0u;
    static constexpr Types::U32 PARAM_VARYING_COUNT = 1u;
    static constexpr Types::U32 PARAM_BOOLEAN_CF_MASK = 2u;
    static constexpr Types::U32 PARAM_FULL_COUNT = 3u;
    static constexpr Types::U32 PARAM_MERGED = 4u;
    static constexpr Types::U32 PARAM_SKIP_PREAMBLE = 5u;
    static constexpr Types::U32 PARAM_WORDS = 6u;

    static constexpr Types::U32 LOG_ENTRY_WORDS = 4u;
    static constexpr Types::U32 DEFAULT_BLOCK_LIMIT = 1u << 20;

    static constexpr Types::U32 BINDING_SLOTS = 32u;

    struct Binding
    {
        Types::U32 base;
        Types::U32 samplerBase;
        Types::U32 texture;
        Types::U32 sampler;
        Types::U32 textureSlot;
        Types::U32 samplerSlot;
    };

    static constexpr Types::U32 UBO_SLOTS = 16u;

    struct UboBinding
    {
        bool bindless;
        Types::U32 base;
        Types::U32 index;
    };

    static constexpr Types::U32 IMAGE_SLOTS = 16u;

    struct ImageBinding
    {
        bool bindless;
        Types::U32 base;
        Types::U32 index;
    };

    struct Bindings
    {
        Binding entries[BINDING_SLOTS];
        Types::U32 count;
        Types::U32 usedTextures;
        Types::U32 usedSamplers;
        UboBinding ubos[UBO_SLOTS];
        Types::U32 uboCount;
        ImageBinding images[IMAGE_SLOTS];
        Types::U32 imageCount;
    };

    struct Options
    {
        const char* name;
        bool skipPreamble;
        bool preambleOnly;
        Types::U32 blockLimit;
        bool fragment;
        bool sampling;
        bool fixedSamples;
        bool compute;
        bool vertex;
    };

    struct Output
    {
        std::string source;
        std::string name;
        Types::U32 fullComponents;
        Types::U32 privateComponents;
        Types::U32 halfComponents;
        bool mergedRegs;
        bool branches;
        bool predication;
        bool aliases;
        bool simdWaves;
        Types::U32 firstUnsupported;
        const char* unsupportedReason;
    };

    const char* Runtime();
    const char* TestEnvironment();
    bool AssignBindings(const Ir3::Program& program, Bindings& bindings);
    const Binding* FindBinding(const Bindings& bindings, const Ir3::Program& program, Types::U32 pc);
    bool FindUbo(const Bindings& bindings, const Ir3Isa::Instr& instr, Types::U32& slot);
    bool FindImage(const Bindings& bindings, const Ir3::Program& program, Types::U32 pc, Types::U32& slot);
    bool IsImageOp(Ir3Isa::Op op);
    bool Translate(const Ir3::Program& program, const Options& options, Output& output);
    std::string TestKernel(const Output& output, const char* kernelName);
    Types::U32 TestHash(Types::U32 value);
    Types::U32 TestHash2(Types::U32 first, Types::U32 second);
}
