#pragma once

#include "GpuMemory.hpp"
#include "Types.hpp"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace GpuReplay
{
    struct Buffer
    {
        Types::U64 iova;
        Types::U64 offset;
        Types::U32 bytes;
    };

    struct Stream
    {
        Types::U64 iova;
        Types::U32 dwords;
    };

    struct Submission
    {
        std::string text;
        Types::U32 context;
        std::vector<Stream> streams;
        std::vector<Buffer> buffers;
    };

    struct Capture
    {
        std::vector<Types::U8> data;
        std::vector<Submission> submissions;
    };

    static constexpr Types::U64 CHUNK_BYTES = 64ull * 1024ull * 1024ull;
    static constexpr Types::U64 CHUNK_ALIGNMENT = 16384ull;

    struct ChunkRelease
    {
        void operator()(Types::U8* chunk) const;
    };

    struct Memory
    {
        std::unordered_map<Types::U64, Types::U8*> pages;
        std::vector<std::unique_ptr<Types::U8, ChunkRelease>> chunks;
        Types::U64 chunkUsed = CHUNK_BYTES;
        Types::U64 faults = 0u;
        Types::U64 created = 0u;
        Types::U64 lastPage = 0u;
        Types::U8* lastHost = nullptr;
        std::mutex lock;
    };

    bool Parse(const Types::U8* bytes, Types::U64 length, Capture& capture);
    bool Load(const char* path, Capture& capture);

    void Apply(const Capture& capture, const Submission& submission, Memory& memory);
    GpuMemory::Space SpaceFor(Memory& memory);
}
