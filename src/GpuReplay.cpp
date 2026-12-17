#include "GpuReplay.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

static constexpr Types::U32 RD_CMD = 2u;
static constexpr Types::U32 RD_GPUADDR = 3u;
static constexpr Types::U32 RD_CMDSTREAM_ADDR = 6u;
static constexpr Types::U32 RD_BUFFER_CONTENTS = 12u;

static Types::U32 Word(const Types::U8* bytes)
{
    Types::U32 value = 0;

    std::memcpy(&value, bytes, 4u);

    return value;
}

static Types::U32 ContextOf(const std::string& text)
{
    const std::size_t at = text.find(" ctx ");

    if (at == std::string::npos) return 0xFFFFFFFFu;

    return static_cast<Types::U32>(std::strtoul(text.c_str() + at + 5u, nullptr, 10));
}

bool GpuReplay::Parse(const Types::U8* bytes, Types::U64 length, GpuReplay::Capture& capture)
{
    capture.data.assign(bytes, bytes + length);
    capture.submissions.clear();

    GpuReplay::Submission current;
    Types::U64 pendingIova = 0;
    Types::U32 pendingBytes = 0;
    Types::U64 offset = 0;

    current.context = 0xFFFFFFFFu;

    const auto finish = [&]() {
        if (current.streams.empty()) return;

        capture.submissions.push_back(current);
        current.streams.clear();
        current.buffers.clear();
        current.text.clear();
        current.context = 0xFFFFFFFFu;
    };

    while (offset + 8u <= length)
    {
        const Types::U32 type = Word(bytes + offset);
        const Types::U32 size = Word(bytes + offset + 4u);

        if (type == 0xFFFFFFFFu && size == 0xFFFFFFFFu)
        {
            offset += 8u;
            continue;
        }

        offset += 8u;

        if (offset + size > length) return false;

        const Types::U8* body = bytes + offset;

        if (type == RD_CMD)
        {
            finish();
            current.text.assign(reinterpret_cast<const char*>(body), strnlen(reinterpret_cast<const char*>(body), size));
            current.context = ContextOf(current.text);
        }
        else if (type == RD_GPUADDR && size >= 12u)
        {
            pendingIova = static_cast<Types::U64>(Word(body)) | (static_cast<Types::U64>(Word(body + 8u)) << 32);
            pendingBytes = Word(body + 4u);
        }
        else if (type == RD_BUFFER_CONTENTS)
        {
            GpuReplay::Buffer buffer;
            buffer.iova = pendingIova;
            buffer.offset = offset;
            buffer.bytes = pendingBytes < size ? pendingBytes : size;
            current.buffers.push_back(buffer);
        }
        else if (type == RD_CMDSTREAM_ADDR && size >= 12u)
        {
            GpuReplay::Stream stream;
            stream.iova = static_cast<Types::U64>(Word(body)) | (static_cast<Types::U64>(Word(body + 8u)) << 32);
            stream.dwords = Word(body + 4u);
            current.streams.push_back(stream);
        }

        offset += size;
    }

    finish();

    return true;
}

bool GpuReplay::Load(const char* path, GpuReplay::Capture& capture)
{
    std::FILE* file = std::fopen(path, "rb");

    if (file == nullptr) return false;

    std::vector<Types::U8> bytes;
    Types::U8 chunk[1 << 16];
    std::size_t got = 0;

    while ((got = std::fread(chunk, 1, sizeof(chunk), file)) > 0u) bytes.insert(bytes.end(), chunk, chunk + got);

    std::fclose(file);

    return GpuReplay::Parse(bytes.data(), bytes.size(), capture);
}

static Types::U8* PageOf(GpuReplay::Memory& memory, Types::U64 page, bool create)
{
    std::lock_guard<std::mutex> guard(memory.lock);

    if (memory.lastHost != nullptr && memory.lastPage == page) return memory.lastHost;

    auto found = memory.pages.find(page);

    if (found == memory.pages.end())
    {
        if (!create) return nullptr;

        if (memory.chunkUsed + GpuMemory::PAGE_BYTES > GpuReplay::CHUNK_BYTES)
        {
            Types::U8* chunk = static_cast<Types::U8*>(std::aligned_alloc(GpuReplay::CHUNK_ALIGNMENT, GpuReplay::CHUNK_BYTES));

            if (chunk == nullptr) return nullptr;

            memory.chunks.emplace_back(chunk);
            memory.chunkUsed = 0u;
            GpuMemory::RegisterHostRegion(chunk, GpuReplay::CHUNK_BYTES);
        }

        Types::U8* fresh = memory.chunks.back().get() + memory.chunkUsed;

        memory.chunkUsed += GpuMemory::PAGE_BYTES;
        std::memset(fresh, 0, GpuMemory::PAGE_BYTES);
        found = memory.pages.emplace(page, fresh).first;
        ++memory.created;
    }

    memory.lastPage = page;
    memory.lastHost = found->second;

    return memory.lastHost;
}

void GpuReplay::ChunkRelease::operator()(Types::U8* chunk) const
{
    GpuMemory::UnregisterHostRegion(chunk);
    std::free(chunk);
}

void GpuReplay::Apply(const GpuReplay::Capture& capture, const GpuReplay::Submission& submission, GpuReplay::Memory& memory)
{
    for (const GpuReplay::Buffer& buffer : submission.buffers)
    {
        Types::U64 done = 0;

        while (done < buffer.bytes)
        {
            const Types::U64 iova = buffer.iova + done;
            const Types::U64 page = iova & ~GpuMemory::PAGE_OFFSET_MASK;
            const Types::U64 within = iova - page;
            const Types::U64 chunk = (GpuMemory::PAGE_BYTES - within) < (buffer.bytes - done) ? (GpuMemory::PAGE_BYTES - within)
                                                                                             : (buffer.bytes - done);

            std::memcpy(PageOf(memory, page, true) + within, capture.data.data() + buffer.offset + done, chunk);

            done += chunk;
        }
    }
}

static Types::U8* ReplayPage(void* opaque, Types::U64 page, bool write)
{
    GpuReplay::Memory& memory = *static_cast<GpuReplay::Memory*>(opaque);
    Types::U8* host = PageOf(memory, page, write);

    if (host == nullptr)
    {
        std::lock_guard<std::mutex> guard(memory.lock);

        ++memory.faults;
    }

    return host;
}

GpuMemory::Space GpuReplay::SpaceFor(GpuReplay::Memory& memory)
{
    GpuMemory::Space space;
    space.page = ReplayPage;
    space.opaque = &memory;

    return space;
}
