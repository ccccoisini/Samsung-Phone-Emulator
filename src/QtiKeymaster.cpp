#include "QtiKeymaster.hpp"

#include "Log.hpp"
#include "Memory.hpp"
#include "Scm.hpp"
#include "Spss.hpp"
#include "Spu.hpp"

#include <cstring>

static Types::U32 gForwarded = 0;
static Types::U32 gUnimplemented = 0;

static Types::U32 Load32(const Types::U8* bytes)
{
    return static_cast<Types::U32>(bytes[0]) | (static_cast<Types::U32>(bytes[1]) << 8) | (static_cast<Types::U32>(bytes[2]) << 16) |
           (static_cast<Types::U32>(bytes[3]) << 24);
}

static void Store32(Types::U8* bytes, Types::U32 value)
{
    bytes[0] = static_cast<Types::U8>(value);
    bytes[1] = static_cast<Types::U8>(value >> 8);
    bytes[2] = static_cast<Types::U8>(value >> 16);
    bytes[3] = static_cast<Types::U8>(value >> 24);
}

static bool Status(Types::U8* response, Types::U32 capacity, Types::I32 status, Types::U32& used)
{
    if (capacity < QtiKeymaster::STATUS_RESPONSE_BYTES) return false;

    std::memset(response, 0, QtiKeymaster::STATUS_RESPONSE_BYTES);
    Store32(response, static_cast<Types::U32>(status));
    used = QtiKeymaster::STATUS_RESPONSE_BYTES;

    return true;
}

static bool SpuInit(const Types::U8* request, Types::U32 length, Types::U8* response, Types::U32 capacity, Types::U32& used)
{
    if (length < QtiKeymaster::SPU_INIT_REQUEST_BYTES) return Status(response, capacity, QtiKeymaster::ERROR_INVALID_ARGUMENT, used);

    const Types::GuestPhys shared = static_cast<Types::GuestPhys>(Load32(request + 4)) |
                                    (static_cast<Types::GuestPhys>(Load32(request + 8)) << 32);
    const Types::U32 sharedBytes = Load32(request + 0xC);

    if (!Spss::IsBooted()) return Status(response, capacity, QtiKeymaster::ERROR_HARDWARE_TYPE_UNAVAILABLE, used);

    Types::U8 material[Spu::KEY_MATERIAL_BYTES] = {};

    if (shared == 0)
    {
        Scm::KeyMintPresharedSecret(material);
        Spu::KeymasterProvision(material);
        std::memset(material, 0, sizeof(material));

        LOG_INFO(Log::Category::Smc, "scm: qti keymaster spu init carried no mailbox address, sp_keymaster is reached over the trustzone link");

        return Status(response, capacity, QtiKeymaster::ERROR_OK, used);
    }

    Store32(material, Spu::KEY_MATERIAL_MAGIC);
    Store32(material + 4, Spu::SECRET_BYTES);
    Scm::KeyMintPresharedSecret(material + 8);

    const bool written = shared != 0 && Types::IsOk(Memory::WriteBlock(shared, material, sizeof(material)));

    std::memset(material, 0, sizeof(material));

    if (!written || !Spu::KeymasterInit(shared, sharedBytes))
    {
        LOG_WARN(Log::Category::Smc, "scm: qti keymaster could not hand the strongbox mailbox 0x%llx+0x%x to the secure processor",
                 static_cast<unsigned long long>(shared), sharedBytes);

        return Status(response, capacity, QtiKeymaster::ERROR_SECURE_HW_COMMUNICATION_FAILED, used);
    }

    return Status(response, capacity, QtiKeymaster::ERROR_OK, used);
}

static bool IsStrongBoxCommand(Types::U32 command)
{
    if (command >= QtiKeymaster::CMD_STRONGBOX_FIRST && command <= QtiKeymaster::CMD_STRONGBOX_LAST) return true;
    if (command >= QtiKeymaster::CMD_STRONGBOX_KEYMINT_FIRST && command <= QtiKeymaster::CMD_STRONGBOX_KEYMINT_LAST) return true;

    return command == QtiKeymaster::CMD_KEYMINT_CONFIGURE;
}

static bool Forward(Types::U32 command, const Types::U8* request, Types::U32 length, Types::U8* response, Types::U32 capacity,
                    Types::U32& used)
{
    if (!Spss::IsBooted()) return Status(response, capacity, QtiKeymaster::ERROR_HARDWARE_TYPE_UNAVAILABLE, used);

    if (!Spu::KeymasterReady())
    {
        Types::U8 secret[Spu::SECRET_BYTES];

        Scm::KeyMintPresharedSecret(secret);
        Spu::KeymasterProvision(secret);
        std::memset(secret, 0, sizeof(secret));
    }

    ++gForwarded;

    if (Spu::KeymasterCall(request, length, response, capacity, used)) return true;

    LOG_WARN(Log::Category::Smc, "scm: qti keymaster could not reach sp_keymaster for command 0x%x (%u request bytes)", command, length);

    return Status(response, capacity, QtiKeymaster::ERROR_SECURE_HW_COMMUNICATION_FAILED, used);
}

bool QtiKeymaster::Serve(const Types::U8* request, Types::U32 requestLength, Types::U8* response, Types::U32 capacity, Types::U32& used)
{
    used = 0;

    if (requestLength < 4) return false;

    const Types::U32 command = Load32(request);

    LOG_DEBUG(Log::Category::Smc, "scm: qti keymaster command 0x%x with %u request bytes", command, requestLength);

    if (command == QtiKeymaster::CMD_GET_VERSION)
    {
        if (capacity < QtiKeymaster::VERSION_RESPONSE_BYTES) return false;

        Store32(response, 0);
        Store32(response + 4, QtiKeymaster::API_MAJOR_VERSION);
        Store32(response + 8, QtiKeymaster::API_MINOR_VERSION);
        Store32(response + 12, QtiKeymaster::TA_MAJOR_VERSION);
        Store32(response + 16, QtiKeymaster::TA_MINOR_VERSION);
        used = QtiKeymaster::VERSION_RESPONSE_BYTES;

        return true;
    }

    if (command == QtiKeymaster::CMD_SET_VERSION || command == QtiKeymaster::CMD_GET_DATE_SUPPORT ||
        command == QtiKeymaster::CMD_SPU_SSR_RESET_FLAGS || command == QtiKeymaster::CMD_KEYMINT_SET_VERSION)
    {
        return Status(response, capacity, QtiKeymaster::ERROR_OK, used);
    }

    if (command == QtiKeymaster::CMD_SPU_INIT) return SpuInit(request, requestLength, response, capacity, used);
    if (IsStrongBoxCommand(command)) return Forward(command, request, requestLength, response, capacity, used);

    ++gUnimplemented;

    LOG_DEBUG(Log::Category::Smc, "scm: qti keymaster command 0x%x is outside the strongbox interface", command);

    return Status(response, capacity, QtiKeymaster::ERROR_UNIMPLEMENTED, used);
}

Types::U32 QtiKeymaster::ForwardedCount()
{
    return gForwarded;
}

Types::U32 QtiKeymaster::UnimplementedCount()
{
    return gUnimplemented;
}
