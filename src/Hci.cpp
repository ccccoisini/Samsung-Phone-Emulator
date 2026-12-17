#include "Hci.hpp"

#include "Crypto.hpp"

#include <cstring>

struct CommandRow
{
    Types::U16 opcode;
    Types::U8 octet;
    Types::U8 bit;
    Types::U8 minimumLength;
    bool statusEvent;
};

static constexpr Types::U8 NO_BIT = 0xFF;

static const CommandRow COMMANDS[] =
{
    { 0x0401, 0, 0, 5, true }, { 0x0402, 0, 1, 0, false }, { 0x0405, 0, 4, 13, true }, { 0x0406, 0, 5, 3, true },
    { 0x0408, 0, 7, 6, false }, { 0x0409, 1, 0, 7, true }, { 0x040A, 1, 1, 7, true }, { 0x040B, 1, 2, 22, false },
    { 0x040C, 1, 3, 6, false }, { 0x040D, 1, 4, 23, false }, { 0x040E, 1, 5, 6, false }, { 0x040F, 1, 6, 4, true },
    { 0x0411, 1, 7, 2, true }, { 0x0413, 2, 0, 3, true }, { 0x0415, 2, 1, 2, true }, { 0x0419, 2, 3, 10, true },
    { 0x041A, 2, 4, 6, false }, { 0x041B, 2, 5, 2, true }, { 0x041C, 2, 6, 3, true }, { 0x041D, 2, 7, 2, true },
    { 0x041F, 3, 0, 2, true }, { 0x0428, 16, 3, 17, true }, { 0x0429, 16, 4, 21, true }, { 0x042A, 16, 5, 7, true },
    { 0x042B, 18, 7, 9, false }, { 0x042C, 19, 0, 6, false }, { 0x042D, 19, 1, 6, false }, { 0x042E, 19, 2, 10, false },
    { 0x042F, 19, 3, 6, false }, { 0x0430, 19, 4, 38, false }, { 0x0433, 19, 7, 6, false }, { 0x0434, 20, 3, 7, false },
    { 0x043D, 29, 3, 59, true }, { 0x043E, 29, 4, 63, true },
    { 0x0803, 4, 2, 10, true }, { 0x0804, 4, 3, 2, true }, { 0x0809, 4, 7, 2, false }, { 0x080B, 5, 0, 7, true },
    { 0x080C, 5, 1, 2, false }, { 0x080D, 5, 2, 4, false }, { 0x080E, 5, 3, 0, false }, { 0x080F, 5, 4, 2, false },
    { 0x0811, 17, 4, 8, false },
    { 0x0C01, 5, 6, 8, false }, { 0x0C03, 5, 7, 0, false }, { 0x0C05, 6, 0, 1, false }, { 0x0C08, 6, 1, 2, false },
    { 0x0C09, 6, 2, 0, false }, { 0x0C0A, 6, 3, 1, false }, { 0x0C0D, 6, 5, 7, false }, { 0x0C11, 6, 6, 1, false },
    { 0x0C12, 6, 7, 7, false }, { 0x0C13, 7, 0, 248, false }, { 0x0C14, 7, 1, 0, false }, { 0x0C15, 7, 2, 0, false },
    { 0x0C16, 7, 3, 2, false }, { 0x0C17, 7, 4, 0, false }, { 0x0C18, 7, 5, 2, false }, { 0x0C19, 7, 6, 0, false },
    { 0x0C1A, 7, 7, 1, false }, { 0x0C1B, 8, 0, 0, false }, { 0x0C1C, 8, 1, 4, false }, { 0x0C1D, 8, 2, 0, false },
    { 0x0C1E, 8, 3, 4, false }, { 0x0C1F, 8, 4, 0, false }, { 0x0C20, 8, 5, 1, false }, { 0x0C23, 9, 0, 0, false },
    { 0x0C24, 9, 1, 3, false }, { 0x0C25, 9, 2, 0, false }, { 0x0C26, 9, 3, 2, false }, { 0x0C27, 9, 4, 2, false },
    { 0x0C28, 9, 5, 4, false }, { 0x0C2D, 10, 2, 3, false }, { 0x0C2E, 10, 3, 0, false }, { 0x0C2F, 10, 4, 1, false },
    { 0x0C31, 10, 5, 1, false }, { 0x0C33, 10, 6, 7, false }, { 0x0C35, 10, 7, 1, false }, { 0x0C36, 11, 0, 2, false },
    { 0x0C37, 11, 1, 4, false }, { 0x0C38, 11, 2, 0, false }, { 0x0C39, 11, 3, 0, false }, { 0x0C3A, 11, 4, 4, false },
    { 0x0C3F, 12, 1, 10, false }, { 0x0C42, 12, 4, 0, false }, { 0x0C43, 12, 5, 1, false }, { 0x0C44, 12, 6, 0, false },
    { 0x0C45, 12, 7, 1, false }, { 0x0C46, 13, 0, 0, false }, { 0x0C47, 13, 1, 1, false }, { 0x0C51, 17, 0, 0, false },
    { 0x0C52, 17, 1, 241, false }, { 0x0C55, 17, 5, 0, false }, { 0x0C56, 17, 6, 1, false }, { 0x0C57, 17, 7, 0, false },
    { 0x0C58, 18, 0, 0, false }, { 0x0C59, 18, 1, 1, false }, { 0x0C5A, 18, 2, 0, false }, { 0x0C5B, 18, 3, 1, false },
    { 0x0C5F, 19, 6, 3, true }, { 0x0C63, 22, 2, 8, false }, { 0x0C6C, 24, 5, 0, false }, { 0x0C6D, 24, 6, 2, false },
    { 0x0C79, 32, 3, 0, false }, { 0x0C7A, 32, 4, 1, false }, { 0x0C7B, 32, 5, 2, false }, { 0x0C7C, 32, 6, 4, false },
    { 0x0C7D, 32, 7, 0, false }, { 0x0C7E, 33, 1, 0, false }, { 0x0C7F, 33, 2, 2, false }, { 0x0C80, 33, 3, 0, false },
    { 0x0C81, 33, 4, 2, false },
    { 0x1001, 14, 3, 0, false }, { 0x1002, NO_BIT, 0, 0, false }, { 0x1003, 14, 5, 0, false }, { 0x1004, 14, 6, 1, false },
    { 0x1005, 14, 7, 0, false }, { 0x1009, 15, 1, 0, false }, { 0x100B, 29, 5, 0, false }, { 0x100C, 41, 4, 0, false },
    { 0x1401, 15, 2, 2, false }, { 0x1402, 15, 3, 2, false }, { 0x1403, 15, 4, 2, false }, { 0x1405, 15, 5, 2, false },
    { 0x1406, 15, 6, 2, false }, { 0x1407, 15, 7, 3, false }, { 0x1408, 20, 4, 2, false },
    { 0x2001, 25, 0, 8, false }, { 0x2002, 25, 1, 0, false }, { 0x2003, 25, 2, 0, false }, { 0x2005, 25, 4, 6, false },
    { 0x2006, 25, 5, 15, false }, { 0x2007, 25, 6, 0, false }, { 0x2008, 25, 7, 32, false }, { 0x2009, 26, 0, 32, false },
    { 0x200A, 26, 1, 1, false }, { 0x200B, 26, 2, 7, false }, { 0x200C, 26, 3, 2, false }, { 0x200D, 26, 4, 25, true },
    { 0x200E, 26, 5, 0, false }, { 0x200F, 26, 6, 0, false }, { 0x2010, 26, 7, 0, false }, { 0x2011, 27, 0, 7, false },
    { 0x2012, 27, 1, 7, false }, { 0x2013, 27, 2, 14, true }, { 0x2014, 27, 3, 5, false }, { 0x2015, 27, 4, 2, false },
    { 0x2016, 27, 5, 2, true }, { 0x2017, 27, 6, 32, false }, { 0x2018, 27, 7, 0, false }, { 0x2019, 28, 0, 28, true },
    { 0x201A, 28, 1, 18, false }, { 0x201B, 28, 2, 2, false }, { 0x201C, 28, 3, 0, false }, { 0x2020, 33, 5, 14, false },
    { 0x2021, 33, 6, 3, false }, { 0x2022, 33, 7, 6, false }, { 0x2023, 34, 0, 0, false }, { 0x2024, 34, 1, 4, false },
    { 0x2027, 34, 4, 39, false }, { 0x2028, 34, 5, 7, false }, { 0x2029, 34, 6, 0, false }, { 0x202A, 34, 7, 0, false },
    { 0x202B, 35, 0, 7, false }, { 0x202C, 35, 1, 7, false }, { 0x202D, 35, 2, 1, false }, { 0x202E, 35, 3, 2, false },
    { 0x202F, 35, 4, 0, false }, { 0x2030, 35, 5, 2, false }, { 0x2031, 35, 6, 3, false }, { 0x2032, 35, 7, 7, true },
    { 0x2035, 36, 2, 7, false }, { 0x2036, 36, 3, 25, false }, { 0x2037, 36, 4, 4, false }, { 0x2038, 36, 5, 4, false },
    { 0x2039, 36, 6, 2, false }, { 0x203A, 36, 7, 0, false }, { 0x203B, 37, 0, 0, false }, { 0x203C, 37, 1, 1, false },
    { 0x203D, 37, 2, 0, false }, { 0x203E, 37, 3, 7, false }, { 0x203F, 37, 4, 3, false }, { 0x2040, 37, 5, 2, false },
    { 0x2041, 37, 6, 3, false }, { 0x2042, 37, 7, 6, false }, { 0x2043, 38, 0, 10, true }, { 0x2044, 38, 1, 14, true },
    { 0x2045, 38, 2, 0, false }, { 0x2046, 38, 3, 2, false }, { 0x2047, 38, 4, 8, false }, { 0x2048, 38, 5, 8, false },
    { 0x2049, 38, 6, 0, false }, { 0x204A, 38, 7, 0, false }, { 0x204B, 39, 0, 0, false }, { 0x204C, 39, 1, 0, false },
    { 0x204D, 39, 2, 4, false }, { 0x204E, 39, 3, 8, false }, { 0x2060, 41, 6, 0, false }
};

static constexpr Types::U32 COMMAND_COUNT = static_cast<Types::U32>(sizeof(COMMANDS) / sizeof(COMMANDS[0]));

static constexpr Types::U8 LOCAL_FEATURES_PAGE0[8] = { 0xFF, 0xFE, 0x8F, 0xFE, 0xD8, 0x3F, 0x5B, 0x87 };
static constexpr Types::U8 LOCAL_FEATURES_PAGE2[8] = { 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static constexpr Types::U8 LE_FEATURES[8] = { 0xFF, 0x79, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static constexpr Types::U8 LE_SUPPORTED_STATES[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x03, 0x00, 0x00 };
static constexpr Types::U8 DEFAULT_EVENT_MASK[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x1F, 0x00, 0x00 };
static constexpr Types::U8 DEFAULT_LE_EVENT_MASK[8] = { 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static constexpr Types::U8 GIAC_LAP[3] = { 0x33, 0x8B, 0x9E };

static constexpr Types::U8 LINK_TYPE_ACL = 0x01;
static constexpr Types::U8 EXTENDED_ADVERTISING_PARAMETERS = 25;
static constexpr Types::U8 MAX_ADVERTISING_HANDLE = 0xEF;
static constexpr Types::U16 LEGACY_PROPERTIES_BIT = 0x0010;

static void Put16(Types::U8* bytes, Types::U16 value)
{
    bytes[0] = static_cast<Types::U8>(value & 0xFFu);
    bytes[1] = static_cast<Types::U8>(value >> 8);
}

static Types::U16 Get16(const Types::U8* bytes)
{
    return static_cast<Types::U16>(bytes[0] | (bytes[1] << 8));
}

static const CommandRow* FindCommand(Types::U16 opcode)
{
    for (Types::U32 index = 0; index < COMMAND_COUNT; ++index)
    {
        if (COMMANDS[index].opcode == opcode) return &COMMANDS[index];
    }

    return nullptr;
}

static Types::U64 NextRandom(Hci::State& state)
{
    Types::U64 value = state.randomState != 0 ? state.randomState : 0x9E3779B97F4A7C15ull;

    value ^= value << 13;
    value ^= value >> 7;
    value ^= value << 17;
    state.randomState = value;

    return value;
}

static void FillRandom(Hci::State& state, Types::U8* bytes, Types::U32 length)
{
    for (Types::U32 index = 0; index < length; ++index) bytes[index] = static_cast<Types::U8>(NextRandom(state) >> 24);
}

static void Complete(Types::U16 opcode, Types::U8 status, Hci::EventSink sink, void* context)
{
    Hci::SendCommandComplete(opcode, &status, 1, sink, context);
}

static void CompleteHandle(Types::U16 opcode, Types::U8 status, const Types::U8* parameters, const Types::U8* extra, Types::U32 extraLength,
                           Hci::EventSink sink, void* context)
{
    Types::U8 reply[16] = {};

    reply[0] = status;
    reply[1] = parameters[0];
    reply[2] = parameters[1] & 0x0Fu;

    for (Types::U32 index = 0; index < extraLength && index + 3 < sizeof(reply); ++index) reply[3 + index] = extra ? extra[index] : 0;

    Hci::SendCommandComplete(opcode, reply, 3 + extraLength, sink, context);
}

static void CompleteAddress(Types::U16 opcode, Types::U8 status, const Types::U8* address, Hci::EventSink sink, void* context)
{
    Types::U8 reply[7] = {};

    reply[0] = status;
    std::memcpy(reply + 1, address, 6);

    Hci::SendCommandComplete(opcode, reply, sizeof(reply), sink, context);
}

static void SendLeEvent(const Hci::State& state, const Types::U8* parameters, Types::U32 length, Hci::EventSink sink, void* context)
{
    if (!Hci::EventEnabled(state, Hci::EVENT_LE_META)) return;
    if (!Hci::LeEventEnabled(state, parameters[0])) return;

    Hci::SendEvent(Hci::EVENT_LE_META, parameters, length, sink, context);
}

static void SendLeConnectionFailure(const Hci::State& state, Types::U8 status, bool extended, Hci::EventSink sink, void* context)
{
    Types::U8 event[31] = {};

    if (extended || Hci::LeEventEnabled(state, Hci::LE_ENHANCED_CONNECTION_COMPLETE))
    {
        event[0] = Hci::LE_ENHANCED_CONNECTION_COMPLETE;
        event[1] = status;
        SendLeEvent(state, event, 31, sink, context);
        return;
    }

    event[0] = Hci::LE_CONNECTION_COMPLETE;
    event[1] = status;
    SendLeEvent(state, event, 19, sink, context);
}

static void SendConnectionComplete(const Hci::State& state, Types::U8 status, const Types::U8* address, Hci::EventSink sink,
                                   void* context)
{
    if (!Hci::EventEnabled(state, Hci::EVENT_CONNECTION_COMPLETE)) return;

    Types::U8 event[11] = {};

    event[0] = status;
    std::memcpy(event + 3, address, 6);
    event[9] = LINK_TYPE_ACL;

    Hci::SendEvent(Hci::EVENT_CONNECTION_COMPLETE, event, sizeof(event), sink, context);
}

static void SendRemoteNameComplete(const Hci::State& state, Types::U8 status, const Types::U8* address, Hci::EventSink sink,
                                   void* context)
{
    if (!Hci::EventEnabled(state, Hci::EVENT_REMOTE_NAME_REQUEST_COMPLETE)) return;

    Types::U8 event[255] = {};

    event[0] = status;
    std::memcpy(event + 1, address, 6);

    Hci::SendEvent(Hci::EVENT_REMOTE_NAME_REQUEST_COMPLETE, event, sizeof(event), sink, context);
}

static Hci::AdvertisingSet* FindAdvertisingSet(Hci::State& state, Types::U8 handle)
{
    for (Types::U32 index = 0; index < Hci::ADVERTISING_SETS; ++index)
    {
        Hci::AdvertisingSet& set = state.advertisingSets[index];

        if (set.used != 0 && set.handle == handle) return &set;
    }

    return nullptr;
}

static bool AnyAdvertisingEnabled(const Hci::State& state)
{
    for (Types::U32 index = 0; index < Hci::ADVERTISING_SETS; ++index)
    {
        if (state.advertisingSets[index].used != 0 && state.advertisingSets[index].enabled != 0) return true;
    }

    return false;
}

static bool UsesExtendedAdvertising(Hci::State& state, Types::U16 opcode, Hci::EventSink sink, void* context)
{
    if (state.legacyAdvertisingUsed != 0)
    {
        Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
        return false;
    }

    state.extendedAdvertisingUsed = 1;

    return true;
}

static bool UsesLegacyAdvertising(Hci::State& state, Types::U16 opcode, Hci::EventSink sink, void* context)
{
    if (state.extendedAdvertisingUsed != 0)
    {
        Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
        return false;
    }

    state.legacyAdvertisingUsed = 1;

    return true;
}

static bool AddressEquals(const Types::U8* left, const Types::U8* right, Types::U32 length)
{
    return std::memcmp(left, right, length) == 0;
}

static Types::U8 AddToList(Types::U8* entries, Types::U8* used, Types::U32 capacity, Types::U32 entryBytes, Types::U32 keyBytes,
                           const Types::U8* entry)
{
    for (Types::U32 index = 0; index < capacity; ++index)
    {
        if (used[index] != 0 && AddressEquals(entries + index * entryBytes, entry, keyBytes)) return Hci::STATUS_INVALID_PARAMETERS;
    }

    for (Types::U32 index = 0; index < capacity; ++index)
    {
        if (used[index] != 0) continue;

        std::memcpy(entries + index * entryBytes, entry, entryBytes);
        used[index] = 1;

        return Hci::STATUS_SUCCESS;
    }

    return Hci::STATUS_MEMORY_EXCEEDED;
}

static Types::U8 RemoveFromList(Types::U8* entries, Types::U8* used, Types::U32 capacity, Types::U32 entryBytes, Types::U32 keyBytes,
                                const Types::U8* entry, Types::U8 missingStatus)
{
    for (Types::U32 index = 0; index < capacity; ++index)
    {
        if (used[index] == 0 || !AddressEquals(entries + index * entryBytes, entry, keyBytes)) continue;

        used[index] = 0;
        std::memset(entries + index * entryBytes, 0, entryBytes);

        return Hci::STATUS_SUCCESS;
    }

    return missingStatus;
}

static bool InResolvingList(const Hci::State& state, const Types::U8* identity)
{
    for (Types::U32 index = 0; index < Hci::RESOLVING_LIST_SIZE; ++index)
    {
        if (state.resolvingUsed[index] != 0 && AddressEquals(state.resolvingList[index], identity, 7)) return true;
    }

    return false;
}

static bool HandleLinkControl(Hci::State& state, Types::U64 nowNanos, Types::U16 opcode, const Types::U8* parameters, Hci::EventSink sink,
                              void* context)
{
    switch (opcode)
    {
        case 0x0401:
            if (state.timers.inquiryActive != 0)
            {
                Hci::SendCommandStatus(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            if (parameters[3] == 0 || parameters[3] > 0x30)
            {
                Hci::SendCommandStatus(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            state.timers.inquiryActive = 1;
            state.timers.inquiryEndNanos = nowNanos + static_cast<Types::U64>(parameters[3]) * Hci::INQUIRY_UNIT_NANOS;
            Hci::SendCommandStatus(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0402:
            if (state.timers.inquiryActive == 0)
            {
                Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            state.timers.inquiryActive = 0;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0405:
            if (state.timers.pageActive != 0)
            {
                Hci::SendCommandStatus(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            state.timers.pageActive = 1;
            std::memcpy(state.timers.pageAddress, parameters, 6);
            state.timers.pageEndNanos = nowNanos + static_cast<Types::U64>(state.pageTimeout) * Hci::BASEBAND_SLOT_NANOS;
            Hci::SendCommandStatus(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0408:
            if (state.timers.pageActive == 0 || !AddressEquals(state.timers.pageAddress, parameters, 6))
            {
                CompleteAddress(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, sink, context);
                return true;
            }
            state.timers.pageActive = 0;
            CompleteAddress(opcode, Hci::STATUS_SUCCESS, parameters, sink, context);
            SendConnectionComplete(state, Hci::STATUS_UNKNOWN_CONNECTION, parameters, sink, context);
            return true;
        case 0x0419:
            if (state.timers.remoteNameActive != 0)
            {
                Hci::SendCommandStatus(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            state.timers.remoteNameActive = 1;
            std::memcpy(state.timers.remoteNameAddress, parameters, 6);
            state.timers.remoteNameEndNanos = nowNanos + static_cast<Types::U64>(state.pageTimeout) * Hci::BASEBAND_SLOT_NANOS;
            Hci::SendCommandStatus(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x041A:
            if (state.timers.remoteNameActive == 0 || !AddressEquals(state.timers.remoteNameAddress, parameters, 6))
            {
                CompleteAddress(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, sink, context);
                return true;
            }
            state.timers.remoteNameActive = 0;
            CompleteAddress(opcode, Hci::STATUS_SUCCESS, parameters, sink, context);
            SendRemoteNameComplete(state, Hci::STATUS_UNKNOWN_CONNECTION, parameters, sink, context);
            return true;
        case 0x040B:
        case 0x040C:
        case 0x040D:
        case 0x040E:
        case 0x042B:
        case 0x042C:
        case 0x042D:
        case 0x042E:
        case 0x042F:
        case 0x0430:
        case 0x0433:
        case 0x0434:
            CompleteAddress(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, sink, context);
            return true;
        default:
            break;
    }

    return false;
}

static bool HandleLinkPolicy(Hci::State& state, Types::U16 opcode, const Types::U8* parameters, Hci::EventSink sink, void* context)
{
    Types::U8 reply[4] = {};

    switch (opcode)
    {
        case 0x0809:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 1, sink, context);
            return true;
        case 0x080C:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 2, sink, context);
            return true;
        case 0x080D:
        case 0x0811:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 0, sink, context);
            return true;
        case 0x080E:
            reply[0] = Hci::STATUS_SUCCESS;
            Put16(reply + 1, state.defaultLinkPolicy);
            Hci::SendCommandComplete(opcode, reply, 3, sink, context);
            return true;
        case 0x080F:
            state.defaultLinkPolicy = Get16(parameters);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        default:
            break;
    }

    return false;
}

static void ReplyU8(Types::U16 opcode, Types::U8 value, Hci::EventSink sink, void* context)
{
    const Types::U8 reply[2] = { Hci::STATUS_SUCCESS, value };

    Hci::SendCommandComplete(opcode, reply, sizeof(reply), sink, context);
}

static void ReplyU16(Types::U16 opcode, Types::U16 value, Hci::EventSink sink, void* context)
{
    Types::U8 reply[3] = { Hci::STATUS_SUCCESS, 0, 0 };

    Put16(reply + 1, value);
    Hci::SendCommandComplete(opcode, reply, sizeof(reply), sink, context);
}

static void ReplyU16Pair(Types::U16 opcode, Types::U16 first, Types::U16 second, Hci::EventSink sink, void* context)
{
    Types::U8 reply[5] = {};

    Put16(reply + 1, first);
    Put16(reply + 3, second);
    Hci::SendCommandComplete(opcode, reply, sizeof(reply), sink, context);
}

static void ResetController(Hci::State& state)
{
    Types::U8 address[6];
    const Types::U64 random = state.randomState;
    const Types::U64 commands = state.commandCount;
    const Types::U64 unknown = state.unknownCommandCount;
    const Types::U16 lastUnknown = state.lastUnknownOpcode;
    Types::U8 name[Hci::LOCAL_NAME_BYTES];

    std::memcpy(address, state.bdAddr, sizeof(address));
    std::memcpy(name, state.localName, sizeof(name));

    Hci::ResetState(state, address);

    std::memcpy(state.localName, name, sizeof(name));
    state.randomState = random;
    state.commandCount = commands;
    state.unknownCommandCount = unknown;
    state.lastUnknownOpcode = lastUnknown;
}

static bool HandleBaseband(Hci::State& state, Types::U16 opcode, const Types::U8* parameters, Types::U8 length, Hci::EventSink sink,
                           void* context)
{
    Types::U8 reply[256] = {};

    switch (opcode)
    {
        case 0x0C01:
            std::memcpy(state.eventMask, parameters, 8);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C03:
            ResetController(state);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C05:
        case 0x0C31:
        case 0x0C33:
        case 0x0C3F:
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C35:
            return true;
        case 0x0C08:
        case 0x0C28:
        case 0x0C37:
        case 0x0C7C:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 0, sink, context);
            return true;
        case 0x0C27:
        case 0x0C36:
        case 0x0C7B:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 2, sink, context);
            return true;
        case 0x0C2D:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 1, sink, context);
            return true;
        case 0x0C5F:
            Hci::SendCommandStatus(opcode, Hci::STATUS_UNKNOWN_CONNECTION, sink, context);
            return true;
        case 0x0C09:
            ReplyU8(opcode, state.pinType, sink, context);
            return true;
        case 0x0C0A:
            state.pinType = parameters[0];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C0D:
            ReplyU16Pair(opcode, 0, 0, sink, context);
            return true;
        case 0x0C11:
            ReplyU8(opcode, 0, sink, context);
            return true;
        case 0x0C12:
            ReplyU16(opcode, 0, sink, context);
            return true;
        case 0x0C13:
            std::memcpy(state.localName, parameters, Hci::LOCAL_NAME_BYTES);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C14:
            reply[0] = Hci::STATUS_SUCCESS;
            std::memcpy(reply + 1, state.localName, Hci::LOCAL_NAME_BYTES);
            Hci::SendCommandComplete(opcode, reply, 1 + Hci::LOCAL_NAME_BYTES, sink, context);
            return true;
        case 0x0C15:
            ReplyU16(opcode, state.connectionAcceptTimeout, sink, context);
            return true;
        case 0x0C16:
            state.connectionAcceptTimeout = Get16(parameters);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C17:
            ReplyU16(opcode, state.pageTimeout, sink, context);
            return true;
        case 0x0C18:
            if (Get16(parameters) == 0)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            state.pageTimeout = Get16(parameters);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C19:
            ReplyU8(opcode, state.scanEnable, sink, context);
            return true;
        case 0x0C1A:
            if (parameters[0] > 3)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            state.scanEnable = parameters[0];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C1B:
            ReplyU16Pair(opcode, state.pageScanInterval, state.pageScanWindow, sink, context);
            return true;
        case 0x0C1C:
            state.pageScanInterval = Get16(parameters);
            state.pageScanWindow = Get16(parameters + 2);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C1D:
            ReplyU16Pair(opcode, state.inquiryScanInterval, state.inquiryScanWindow, sink, context);
            return true;
        case 0x0C1E:
            state.inquiryScanInterval = Get16(parameters);
            state.inquiryScanWindow = Get16(parameters + 2);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C1F:
            ReplyU8(opcode, state.authenticationEnable, sink, context);
            return true;
        case 0x0C20:
            state.authenticationEnable = parameters[0];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C23:
            reply[0] = Hci::STATUS_SUCCESS;
            std::memcpy(reply + 1, state.classOfDevice, 3);
            Hci::SendCommandComplete(opcode, reply, 4, sink, context);
            return true;
        case 0x0C24:
            std::memcpy(state.classOfDevice, parameters, 3);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C25:
            ReplyU16(opcode, state.voiceSetting, sink, context);
            return true;
        case 0x0C26:
            state.voiceSetting = Get16(parameters) & 0x03FFu;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C2E:
            ReplyU8(opcode, state.synchronousFlowControl, sink, context);
            return true;
        case 0x0C2F:
            state.synchronousFlowControl = parameters[0];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C38:
            ReplyU8(opcode, Hci::SUPPORTED_IAC, sink, context);
            return true;
        case 0x0C39:
            reply[0] = Hci::STATUS_SUCCESS;
            reply[1] = state.iacCount;
            for (Types::U32 index = 0; index < state.iacCount; ++index) std::memcpy(reply + 2 + index * 3, state.iacLaps[index], 3);
            Hci::SendCommandComplete(opcode, reply, 2u + state.iacCount * 3u, sink, context);
            return true;
        case 0x0C3A:
            if (parameters[0] == 0 || parameters[0] > Hci::SUPPORTED_IAC || length < 1u + parameters[0] * 3u)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            state.iacCount = parameters[0];
            for (Types::U32 index = 0; index < state.iacCount; ++index) std::memcpy(state.iacLaps[index], parameters + 1 + index * 3, 3);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C42:
            ReplyU8(opcode, state.inquiryScanType, sink, context);
            return true;
        case 0x0C43:
            state.inquiryScanType = parameters[0];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C44:
            ReplyU8(opcode, state.inquiryMode, sink, context);
            return true;
        case 0x0C45:
            if (parameters[0] > 2)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            state.inquiryMode = parameters[0];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C46:
            ReplyU8(opcode, state.pageScanType, sink, context);
            return true;
        case 0x0C47:
            state.pageScanType = parameters[0];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C51:
            reply[0] = Hci::STATUS_SUCCESS;
            reply[1] = state.eirFec;
            std::memcpy(reply + 2, state.eir, Hci::EIR_BYTES);
            Hci::SendCommandComplete(opcode, reply, 2 + Hci::EIR_BYTES, sink, context);
            return true;
        case 0x0C52:
            state.eirFec = parameters[0];
            std::memcpy(state.eir, parameters + 1, Hci::EIR_BYTES);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C55:
            ReplyU8(opcode, state.simplePairingMode, sink, context);
            return true;
        case 0x0C56:
            if (parameters[0] > 1)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            if (parameters[0] != 0) state.simplePairingMode = 1;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C57:
            reply[0] = Hci::STATUS_SUCCESS;
            FillRandom(state, reply + 1, 32);
            Hci::SendCommandComplete(opcode, reply, 33, sink, context);
            return true;
        case 0x0C7D:
            reply[0] = Hci::STATUS_SUCCESS;
            FillRandom(state, reply + 1, 64);
            Hci::SendCommandComplete(opcode, reply, 65, sink, context);
            return true;
        case 0x0C58:
            ReplyU8(opcode, static_cast<Types::U8>(state.inquiryTxPower), sink, context);
            return true;
        case 0x0C59:
            state.inquiryTxPower = static_cast<Types::I8>(parameters[0]);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C5A:
            ReplyU8(opcode, state.erroneousDataReporting, sink, context);
            return true;
        case 0x0C5B:
            state.erroneousDataReporting = parameters[0];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C63:
            std::memcpy(state.eventMaskPage2, parameters, 8);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C6C:
            reply[0] = Hci::STATUS_SUCCESS;
            reply[1] = state.leHostSupported;
            reply[2] = 0;
            Hci::SendCommandComplete(opcode, reply, 3, sink, context);
            return true;
        case 0x0C6D:
            state.leHostSupported = parameters[0] != 0 ? 1 : 0;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C79:
            ReplyU8(opcode, state.secureConnectionsHost, sink, context);
            return true;
        case 0x0C7A:
            if (parameters[0] > 1)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            state.secureConnectionsHost = parameters[0];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C7E:
            ReplyU16(opcode, state.extendedPageTimeout, sink, context);
            return true;
        case 0x0C7F:
            state.extendedPageTimeout = Get16(parameters);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x0C80:
            ReplyU16(opcode, state.extendedInquiryLength, sink, context);
            return true;
        case 0x0C81:
            state.extendedInquiryLength = Get16(parameters);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        default:
            break;
    }

    return false;
}

static bool HandleInformational(Hci::State& state, Types::U16 opcode, const Types::U8* parameters, Hci::EventSink sink, void* context)
{
    Types::U8 reply[80] = {};

    switch (opcode)
    {
        case 0x1001:
            reply[1] = Hci::HCI_VERSION;
            Put16(reply + 2, Hci::HCI_REVISION);
            reply[4] = Hci::LMP_VERSION;
            Put16(reply + 5, Hci::MANUFACTURER_QUALCOMM);
            Put16(reply + 7, Hci::LMP_SUBVERSION);
            Hci::SendCommandComplete(opcode, reply, 9, sink, context);
            return true;
        case 0x1002:
            Hci::SupportedCommands(reply + 1);
            Hci::SendCommandComplete(opcode, reply, 1 + Hci::SUPPORTED_COMMAND_BYTES, sink, context);
            return true;
        case 0x1003:
            Hci::LocalFeatures(state, 0, reply + 1);
            Hci::SendCommandComplete(opcode, reply, 9, sink, context);
            return true;
        case 0x1004:
            if (parameters[0] > Hci::MAX_FEATURE_PAGE)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            reply[1] = parameters[0];
            reply[2] = Hci::MAX_FEATURE_PAGE;
            Hci::LocalFeatures(state, parameters[0], reply + 3);
            Hci::SendCommandComplete(opcode, reply, 11, sink, context);
            return true;
        case 0x1005:
            Put16(reply + 1, Hci::ACL_DATA_PACKET_LENGTH);
            reply[3] = Hci::SCO_DATA_PACKET_LENGTH;
            Put16(reply + 4, Hci::ACL_DATA_PACKETS);
            Put16(reply + 6, Hci::SCO_DATA_PACKETS);
            Hci::SendCommandComplete(opcode, reply, 8, sink, context);
            return true;
        case 0x1009:
            std::memcpy(reply + 1, state.bdAddr, 6);
            Hci::SendCommandComplete(opcode, reply, 7, sink, context);
            return true;
        case 0x100B:
            reply[1] = 2;
            reply[2] = 0x02;
            reply[3] = 0x03;
            reply[4] = 0;
            Hci::SendCommandComplete(opcode, reply, 5, sink, context);
            return true;
        case 0x100C:
            reply[1] = 0;
            reply[2] = 16;
            Hci::SendCommandComplete(opcode, reply, 3, sink, context);
            return true;
        default:
            break;
    }

    return false;
}

static bool HandleStatusParameters(Types::U16 opcode, const Types::U8* parameters, Hci::EventSink sink, void* context)
{
    Types::U8 reply[12] = {};

    switch (opcode)
    {
        case 0x1401:
        case 0x1408:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, opcode == 0x1401 ? 2 : 1, sink, context);
            return true;
        case 0x1402:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 0, sink, context);
            return true;
        case 0x1403:
        case 0x1405:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 1, sink, context);
            return true;
        case 0x1406:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 11, sink, context);
            return true;
        case 0x1407:
            if (parameters[2] != 0)
            {
                CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 6, sink, context);
                return true;
            }
            reply[0] = Hci::STATUS_SUCCESS;
            Hci::SendCommandComplete(opcode, reply, 9, sink, context);
            return true;
        default:
            break;
    }

    return false;
}

static void SetAdvertisingData(Types::U8* destination, Types::U16& length, Types::U8 operation, const Types::U8* fragment,
                               Types::U8 fragmentLength, Types::U8& status)
{
    status = Hci::STATUS_SUCCESS;

    if (operation == 4) return;

    if (operation == 1 || operation == 3) length = 0;

    if (operation > 4 || length + fragmentLength > Hci::MAX_ADVERTISING_DATA_BYTES)
    {
        status = Hci::STATUS_INVALID_PARAMETERS;
        return;
    }

    std::memcpy(destination + length, fragment, fragmentLength);
    length = static_cast<Types::U16>(length + fragmentLength);
}

static void HandleExtendedAdvertisingEnable(Hci::State& state, Types::U16 opcode, const Types::U8* parameters, Types::U8 length,
                                            Types::U64 nowNanos, Hci::EventSink sink, void* context)
{
    const Types::U8 enable = parameters[0];
    const Types::U8 count = parameters[1];

    if (length < 2u + count * 4u)
    {
        Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
        return;
    }

    if (count == 0)
    {
        if (enable != 0)
        {
            Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
            return;
        }

        for (Types::U32 index = 0; index < Hci::ADVERTISING_SETS; ++index) state.advertisingSets[index].enabled = 0;

        Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
        return;
    }

    for (Types::U32 entry = 0; entry < count; ++entry)
    {
        if (FindAdvertisingSet(state, parameters[2 + entry * 4]) != nullptr) continue;

        Complete(opcode, Hci::STATUS_UNKNOWN_ADVERTISING_IDENTIFIER, sink, context);
        return;
    }

    for (Types::U32 entry = 0; entry < count; ++entry)
    {
        const Types::U8* record = parameters + 2 + entry * 4;
        Hci::AdvertisingSet* set = FindAdvertisingSet(state, record[0]);
        const Types::U16 duration = Get16(record + 1);

        set->enabled = enable != 0 ? 1 : 0;
        set->maxEvents = record[3];
        set->endNanos = enable != 0 && duration != 0 ? nowNanos + static_cast<Types::U64>(duration) * Hci::SCAN_DURATION_UNIT_NANOS : 0;
    }

    Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
}

static bool HandleLeAdvertising(Hci::State& state, Types::U16 opcode, const Types::U8* parameters, Types::U8 length, Types::U64 nowNanos,
                                Hci::EventSink sink, void* context)
{
    Types::U8 reply[4] = {};
    Types::U8 status = Hci::STATUS_SUCCESS;
    Hci::AdvertisingSet* set = nullptr;

    switch (opcode)
    {
        case 0x2006:
            if (!UsesLegacyAdvertising(state, opcode, sink, context)) return true;
            if (state.legacyAdvertisingEnable != 0)
            {
                Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            std::memcpy(state.legacyAdvertisingParameters, parameters, sizeof(state.legacyAdvertisingParameters));
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2007:
            if (!UsesLegacyAdvertising(state, opcode, sink, context)) return true;
            ReplyU8(opcode, static_cast<Types::U8>(Hci::ADVERTISING_TX_POWER), sink, context);
            return true;
        case 0x2008:
        case 0x2009:
            if (!UsesLegacyAdvertising(state, opcode, sink, context)) return true;
            if (parameters[0] > Hci::LEGACY_ADV_DATA_BYTES)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            std::memcpy(opcode == 0x2008 ? state.legacyAdvertisingData : state.legacyScanResponseData, parameters, Hci::LEGACY_ADV_DATA_BYTES + 1);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x200A:
            if (!UsesLegacyAdvertising(state, opcode, sink, context)) return true;
            state.legacyAdvertisingEnable = parameters[0] != 0 ? 1 : 0;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2035:
            if (!UsesExtendedAdvertising(state, opcode, sink, context)) return true;
            set = FindAdvertisingSet(state, parameters[0]);
            if (set == nullptr)
            {
                Complete(opcode, Hci::STATUS_UNKNOWN_ADVERTISING_IDENTIFIER, sink, context);
                return true;
            }
            std::memcpy(set->randomAddress, parameters + 1, 6);
            set->hasRandomAddress = 1;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2036:
            if (!UsesExtendedAdvertising(state, opcode, sink, context)) return true;
            if (parameters[0] > MAX_ADVERTISING_HANDLE)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            set = FindAdvertisingSet(state, parameters[0]);
            if (set != nullptr && set->enabled != 0)
            {
                Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            for (Types::U32 index = 0; set == nullptr && index < Hci::ADVERTISING_SETS; ++index)
            {
                if (state.advertisingSets[index].used != 0) continue;

                set = &state.advertisingSets[index];
                std::memset(set, 0, sizeof(*set));
                set->used = 1;
                set->handle = parameters[0];
            }
            if (set == nullptr)
            {
                Complete(opcode, Hci::STATUS_MEMORY_EXCEEDED, sink, context);
                return true;
            }
            set->properties = Get16(parameters + 1);
            reply[0] = Hci::STATUS_SUCCESS;
            reply[1] = parameters[EXTENDED_ADVERTISING_PARAMETERS - 6];
            if (reply[1] == 0x7F) reply[1] = static_cast<Types::U8>(Hci::ADVERTISING_TX_POWER);
            if (static_cast<Types::I8>(reply[1]) > Hci::MAX_LE_TX_POWER) reply[1] = static_cast<Types::U8>(Hci::MAX_LE_TX_POWER);
            Hci::SendCommandComplete(opcode, reply, 2, sink, context);
            return true;
        case 0x2037:
        case 0x2038:
            if (!UsesExtendedAdvertising(state, opcode, sink, context)) return true;
            set = FindAdvertisingSet(state, parameters[0]);
            if (set == nullptr)
            {
                Complete(opcode, Hci::STATUS_UNKNOWN_ADVERTISING_IDENTIFIER, sink, context);
                return true;
            }
            if (length < 4u + parameters[3] || ((set->properties & LEGACY_PROPERTIES_BIT) != 0 && parameters[3] > Hci::LEGACY_ADV_DATA_BYTES))
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            if (opcode == 0x2037) SetAdvertisingData(set->data, set->dataLength, parameters[1], parameters + 4, parameters[3], status);
            else SetAdvertisingData(set->scanResponse, set->scanResponseLength, parameters[1], parameters + 4, parameters[3], status);
            Complete(opcode, status, sink, context);
            return true;
        case 0x2039:
            if (!UsesExtendedAdvertising(state, opcode, sink, context)) return true;
            HandleExtendedAdvertisingEnable(state, opcode, parameters, length, nowNanos, sink, context);
            return true;
        case 0x203A:
            if (!UsesExtendedAdvertising(state, opcode, sink, context)) return true;
            ReplyU16(opcode, static_cast<Types::U16>(Hci::MAX_ADVERTISING_DATA_BYTES), sink, context);
            return true;
        case 0x203B:
            if (!UsesExtendedAdvertising(state, opcode, sink, context)) return true;
            ReplyU8(opcode, static_cast<Types::U8>(Hci::ADVERTISING_SETS), sink, context);
            return true;
        case 0x203C:
            if (!UsesExtendedAdvertising(state, opcode, sink, context)) return true;
            set = FindAdvertisingSet(state, parameters[0]);
            if (set == nullptr)
            {
                Complete(opcode, Hci::STATUS_UNKNOWN_ADVERTISING_IDENTIFIER, sink, context);
                return true;
            }
            if (set->enabled != 0 || set->periodicEnabled != 0)
            {
                Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            std::memset(set, 0, sizeof(*set));
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x203D:
            if (!UsesExtendedAdvertising(state, opcode, sink, context)) return true;
            if (AnyAdvertisingEnabled(state))
            {
                Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            std::memset(state.advertisingSets, 0, sizeof(state.advertisingSets));
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x203E:
        case 0x203F:
        case 0x2040:
            if (!UsesExtendedAdvertising(state, opcode, sink, context)) return true;
            set = FindAdvertisingSet(state, parameters[opcode == 0x2040 ? 1 : 0]);
            if (set == nullptr)
            {
                Complete(opcode, Hci::STATUS_UNKNOWN_ADVERTISING_IDENTIFIER, sink, context);
                return true;
            }
            if (opcode == 0x203E) set->periodicConfigured = 1;
            if (opcode == 0x2040)
            {
                if (set->periodicConfigured == 0)
                {
                    Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                    return true;
                }
                set->periodicEnabled = parameters[0] != 0 ? 1 : 0;
            }
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        default:
            break;
    }

    return false;
}

static bool HandleLeScanning(Hci::State& state, Types::U16 opcode, const Types::U8* parameters, Types::U8 length, Types::U64 nowNanos,
                             Hci::EventSink sink, void* context)
{
    switch (opcode)
    {
        case 0x200B:
            if (state.leScanEnable != 0)
            {
                Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            std::memcpy(state.legacyScanParameters, parameters, sizeof(state.legacyScanParameters));
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x200C:
            state.leScanEnable = parameters[0] != 0 ? 1 : 0;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2041:
            if (state.extendedScanEnable != 0)
            {
                Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            std::memset(state.extendedScanParameters, 0, sizeof(state.extendedScanParameters));
            std::memcpy(state.extendedScanParameters, parameters,
                        length < sizeof(state.extendedScanParameters) ? length : sizeof(state.extendedScanParameters));
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2042:
            state.extendedScanEnable = parameters[0] != 0 ? 1 : 0;
            state.timers.leScanEndNanos = 0;
            if (state.extendedScanEnable != 0 && Get16(parameters + 2) != 0 && Get16(parameters + 4) == 0)
            {
                state.timers.leScanEndNanos = nowNanos + static_cast<Types::U64>(Get16(parameters + 2)) * Hci::SCAN_DURATION_UNIT_NANOS;
            }
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x200D:
        case 0x2043:
            if (state.timers.leConnecting != 0)
            {
                Hci::SendCommandStatus(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            state.timers.leConnecting = 1;
            state.timers.leConnectingExtended = opcode == 0x2043 ? 1 : 0;
            Hci::SendCommandStatus(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x200E:
            if (state.timers.leConnecting == 0)
            {
                Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            state.timers.leConnecting = 0;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            SendLeConnectionFailure(state, Hci::STATUS_UNKNOWN_CONNECTION, state.timers.leConnectingExtended != 0, sink, context);
            return true;
        case 0x2044:
            if (state.timers.periodicSyncPending != 0)
            {
                Hci::SendCommandStatus(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            state.timers.periodicSyncPending = 1;
            Hci::SendCommandStatus(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2045:
            if (state.timers.periodicSyncPending == 0)
            {
                Complete(opcode, Hci::STATUS_COMMAND_DISALLOWED, sink, context);
                return true;
            }
            state.timers.periodicSyncPending = 0;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            {
                Types::U8 event[16] = {};

                event[0] = Hci::LE_PERIODIC_ADVERTISING_SYNC_ESTABLISHED;
                event[1] = Hci::STATUS_OPERATION_CANCELLED_BY_HOST;
                SendLeEvent(state, event, sizeof(event), sink, context);
            }
            return true;
        case 0x2046:
            Complete(opcode, Hci::STATUS_UNKNOWN_ADVERTISING_IDENTIFIER, sink, context);
            return true;
        default:
            break;
    }

    return false;
}

static bool HandleLeLists(Hci::State& state, Types::U16 opcode, const Types::U8* parameters, Hci::EventSink sink, void* context)
{
    Types::U8 status = Hci::STATUS_SUCCESS;

    switch (opcode)
    {
        case 0x200F:
            ReplyU8(opcode, static_cast<Types::U8>(Hci::FILTER_ACCEPT_LIST_SIZE), sink, context);
            return true;
        case 0x2010:
            std::memset(state.filterAcceptList, 0, sizeof(state.filterAcceptList));
            std::memset(state.filterAcceptUsed, 0, sizeof(state.filterAcceptUsed));
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2011:
            status = AddToList(&state.filterAcceptList[0][0], state.filterAcceptUsed, Hci::FILTER_ACCEPT_LIST_SIZE, 7, 7, parameters);
            Complete(opcode, status == Hci::STATUS_INVALID_PARAMETERS ? Hci::STATUS_SUCCESS : status, sink, context);
            return true;
        case 0x2012:
            status = RemoveFromList(&state.filterAcceptList[0][0], state.filterAcceptUsed, Hci::FILTER_ACCEPT_LIST_SIZE, 7, 7, parameters,
                                    Hci::STATUS_SUCCESS);
            Complete(opcode, status, sink, context);
            return true;
        case 0x2027:
            status = AddToList(&state.resolvingList[0][0], state.resolvingUsed, Hci::RESOLVING_LIST_SIZE, 39, 7, parameters);
            Complete(opcode, status, sink, context);
            return true;
        case 0x2028:
            status = RemoveFromList(&state.resolvingList[0][0], state.resolvingUsed, Hci::RESOLVING_LIST_SIZE, 39, 7, parameters,
                                    Hci::STATUS_UNKNOWN_CONNECTION);
            Complete(opcode, status, sink, context);
            return true;
        case 0x2029:
            std::memset(state.resolvingList, 0, sizeof(state.resolvingList));
            std::memset(state.resolvingUsed, 0, sizeof(state.resolvingUsed));
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x202A:
            ReplyU8(opcode, static_cast<Types::U8>(Hci::RESOLVING_LIST_SIZE), sink, context);
            return true;
        case 0x202B:
        case 0x202C:
            {
                Types::U8 reply[7] = {};

                reply[0] = InResolvingList(state, parameters) ? Hci::STATUS_SUCCESS : Hci::STATUS_UNKNOWN_CONNECTION;
                if (reply[0] == Hci::STATUS_SUCCESS)
                {
                    FillRandom(state, reply + 1, 6);
                    reply[6] = static_cast<Types::U8>((reply[6] & 0x3Fu) | 0x40u);
                }
                Hci::SendCommandComplete(opcode, reply, sizeof(reply), sink, context);
            }
            return true;
        case 0x204E:
            Complete(opcode, InResolvingList(state, parameters) ? Hci::STATUS_SUCCESS : Hci::STATUS_UNKNOWN_CONNECTION, sink, context);
            return true;
        case 0x2047:
            status = AddToList(&state.periodicAdvertiserList[0][0], state.periodicAdvertiserUsed, Hci::PERIODIC_ADVERTISER_LIST_SIZE, 8, 8,
                               parameters);
            Complete(opcode, status, sink, context);
            return true;
        case 0x2048:
            status = RemoveFromList(&state.periodicAdvertiserList[0][0], state.periodicAdvertiserUsed, Hci::PERIODIC_ADVERTISER_LIST_SIZE, 8,
                                    8, parameters, Hci::STATUS_UNKNOWN_CONNECTION);
            Complete(opcode, status, sink, context);
            return true;
        case 0x2049:
            std::memset(state.periodicAdvertiserList, 0, sizeof(state.periodicAdvertiserList));
            std::memset(state.periodicAdvertiserUsed, 0, sizeof(state.periodicAdvertiserUsed));
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x204A:
            ReplyU8(opcode, static_cast<Types::U8>(Hci::PERIODIC_ADVERTISER_LIST_SIZE), sink, context);
            return true;
        default:
            break;
    }

    return false;
}

static bool HandleLeController(Hci::State& state, Types::U16 opcode, const Types::U8* parameters, Hci::EventSink sink, void* context)
{
    Types::U8 reply[20] = {};

    switch (opcode)
    {
        case 0x2001:
            std::memcpy(state.leEventMask, parameters, 8);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2002:
            Put16(reply + 1, Hci::LE_ACL_DATA_PACKET_LENGTH);
            reply[3] = Hci::LE_ACL_DATA_PACKETS;
            Hci::SendCommandComplete(opcode, reply, 4, sink, context);
            return true;
        case 0x2060:
            Put16(reply + 1, Hci::LE_ACL_DATA_PACKET_LENGTH);
            reply[3] = Hci::LE_ACL_DATA_PACKETS;
            Hci::SendCommandComplete(opcode, reply, 7, sink, context);
            return true;
        case 0x2003:
            Hci::LeFeatures(reply + 1);
            Hci::SendCommandComplete(opcode, reply, 9, sink, context);
            return true;
        case 0x2005:
            std::memcpy(state.leRandomAddress, parameters, 6);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2014:
        case 0x202D:
        case 0x204D:
            if (opcode == 0x202D) state.addressResolutionEnable = parameters[0] != 0 ? 1 : 0;
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x202E:
            if (Get16(parameters) == 0 || Get16(parameters) > 0x0E10)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            state.rpaTimeout = Get16(parameters);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x2017:
            {
                Crypto::AesKeySchedule schedule;
                Types::U8 key[16];
                Types::U8 block[16];
                Types::U8 output[16];

                for (Types::U32 index = 0; index < 16; ++index)
                {
                    key[index] = parameters[15 - index];
                    block[index] = parameters[31 - index];
                }
                Crypto::AesExpandKey(key, sizeof(key), schedule);
                Crypto::AesEncryptBlock(schedule, block, output);
                for (Types::U32 index = 0; index < 16; ++index) reply[1 + index] = output[15 - index];
                Hci::SendCommandComplete(opcode, reply, 17, sink, context);
            }
            return true;
        case 0x2018:
            FillRandom(state, reply + 1, 8);
            Hci::SendCommandComplete(opcode, reply, 9, sink, context);
            return true;
        case 0x201C:
            std::memcpy(reply + 1, LE_SUPPORTED_STATES, sizeof(LE_SUPPORTED_STATES));
            Hci::SendCommandComplete(opcode, reply, 9, sink, context);
            return true;
        case 0x2015:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 5, sink, context);
            return true;
        case 0x201A:
        case 0x201B:
        case 0x2020:
        case 0x2021:
        case 0x2022:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 0, sink, context);
            return true;
        case 0x2030:
            CompleteHandle(opcode, Hci::STATUS_UNKNOWN_CONNECTION, parameters, nullptr, 2, sink, context);
            return true;
        case 0x2023:
            ReplyU16Pair(opcode, state.suggestedMaxTxOctets, state.suggestedMaxTxTime, sink, context);
            return true;
        case 0x2024:
            if (Get16(parameters) < 27 || Get16(parameters) > Hci::MAX_LE_DATA_OCTETS || Get16(parameters + 2) < 328 ||
                Get16(parameters + 2) > Hci::MAX_LE_DATA_TIME)
            {
                Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
                return true;
            }
            state.suggestedMaxTxOctets = Get16(parameters);
            state.suggestedMaxTxTime = Get16(parameters + 2);
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x202F:
            Put16(reply + 1, Hci::MAX_LE_DATA_OCTETS);
            Put16(reply + 3, Hci::MAX_LE_DATA_TIME);
            Put16(reply + 5, Hci::MAX_LE_DATA_OCTETS);
            Put16(reply + 7, Hci::MAX_LE_DATA_TIME);
            Hci::SendCommandComplete(opcode, reply, 9, sink, context);
            return true;
        case 0x2031:
            state.defaultPhyAll = parameters[0];
            state.defaultPhyTx = parameters[1];
            state.defaultPhyRx = parameters[2];
            Complete(opcode, Hci::STATUS_SUCCESS, sink, context);
            return true;
        case 0x204B:
            reply[1] = static_cast<Types::U8>(Hci::MIN_LE_TX_POWER);
            reply[2] = static_cast<Types::U8>(Hci::MAX_LE_TX_POWER);
            Hci::SendCommandComplete(opcode, reply, 3, sink, context);
            return true;
        case 0x204C:
            Hci::SendCommandComplete(opcode, reply, 5, sink, context);
            return true;
        default:
            break;
    }

    return false;
}

void Hci::ResetState(Hci::State& state, const Types::U8* bdAddr)
{
    std::memset(&state, 0, sizeof(state));

    if (bdAddr) std::memcpy(state.bdAddr, bdAddr, 6);

    std::memcpy(state.eventMask, DEFAULT_EVENT_MASK, 8);
    std::memcpy(state.leEventMask, DEFAULT_LE_EVENT_MASK, 8);

    state.connectionAcceptTimeout = 0x1F40;
    state.pageTimeout = 0x2000;
    state.pageScanInterval = 0x0800;
    state.pageScanWindow = 0x0012;
    state.inquiryScanInterval = 0x1000;
    state.inquiryScanWindow = 0x0012;
    state.voiceSetting = 0x0060;
    state.inquiryTxPower = 0;
    state.iacCount = 1;
    std::memcpy(state.iacLaps[0], GIAC_LAP, 3);
    state.extendedPageTimeout = 0;
    state.extendedInquiryLength = 0;
    state.rpaTimeout = 0x0384;
    state.suggestedMaxTxOctets = 27;
    state.suggestedMaxTxTime = 328;
    state.defaultLinkPolicy = 0;
}

void Hci::SendEvent(Types::U8 code, const Types::U8* parameters, Types::U32 length, Hci::EventSink sink, void* context)
{
    Types::U8 packet[3 + Hci::MAX_PARAMETER_BYTES];

    if (sink == nullptr) return;
    if (length > Hci::MAX_PARAMETER_BYTES) length = Hci::MAX_PARAMETER_BYTES;

    packet[0] = Hci::PACKET_EVENT;
    packet[1] = code;
    packet[2] = static_cast<Types::U8>(length);

    if (length != 0) std::memcpy(packet + 3, parameters, length);

    sink(context, packet, 3 + length);
}

void Hci::SendCommandComplete(Types::U16 opcode, const Types::U8* returnParameters, Types::U32 length, Hci::EventSink sink, void* context)
{
    Types::U8 parameters[Hci::MAX_PARAMETER_BYTES];

    if (length > Hci::MAX_PARAMETER_BYTES - 3) length = Hci::MAX_PARAMETER_BYTES - 3;

    parameters[0] = 1;
    Put16(parameters + 1, opcode);

    if (length != 0) std::memcpy(parameters + 3, returnParameters, length);

    Hci::SendEvent(Hci::EVENT_COMMAND_COMPLETE, parameters, 3 + length, sink, context);
}

void Hci::SendCommandStatus(Types::U16 opcode, Types::U8 status, Hci::EventSink sink, void* context)
{
    Types::U8 parameters[4];

    parameters[0] = status;
    parameters[1] = 1;
    Put16(parameters + 2, opcode);

    Hci::SendEvent(Hci::EVENT_COMMAND_STATUS, parameters, sizeof(parameters), sink, context);
}

bool Hci::IsSupportedCommand(Types::U16 opcode)
{
    return FindCommand(opcode) != nullptr;
}

void Hci::SupportedCommands(Types::U8* bitmap)
{
    std::memset(bitmap, 0, Hci::SUPPORTED_COMMAND_BYTES);

    for (Types::U32 index = 0; index < COMMAND_COUNT; ++index)
    {
        if (COMMANDS[index].octet == NO_BIT) continue;

        bitmap[COMMANDS[index].octet] |= static_cast<Types::U8>(1u << COMMANDS[index].bit);
    }
}

void Hci::LocalFeatures(const Hci::State& state, Types::U8 page, Types::U8* features)
{
    std::memset(features, 0, 8);

    if (page == 0) std::memcpy(features, LOCAL_FEATURES_PAGE0, 8);
    if (page == 2) std::memcpy(features, LOCAL_FEATURES_PAGE2, 8);
    if (page != 1) return;

    if (state.simplePairingMode != 0) features[0] |= 0x01u;
    if (state.leHostSupported != 0) features[0] |= 0x02u;
    if (state.secureConnectionsHost != 0) features[0] |= 0x08u;
}

void Hci::LeFeatures(Types::U8* features)
{
    std::memcpy(features, LE_FEATURES, 8);
}

bool Hci::EventEnabled(const Hci::State& state, Types::U8 code)
{
    if (code == 0 || code > 64) return true;

    const Types::U32 bit = code - 1u;

    return (state.eventMask[bit / 8] & (1u << (bit % 8))) != 0;
}

bool Hci::LeEventEnabled(const Hci::State& state, Types::U8 subevent)
{
    if (subevent == 0 || subevent > 64) return false;

    const Types::U32 bit = subevent - 1u;

    return (state.leEventMask[bit / 8] & (1u << (bit % 8))) != 0;
}

void Hci::HandleCommand(Hci::State& state, Types::U64 nowNanos, Types::U16 opcode, const Types::U8* parameters, Types::U8 length,
                        Hci::EventSink sink, void* context)
{
    Types::U8 padded[Hci::MAX_PARAMETER_BYTES + 1] = {};

    ++state.commandCount;

    if (length != 0) std::memcpy(padded, parameters, length);

    const CommandRow* row = FindCommand(opcode);

    if (row == nullptr)
    {
        ++state.unknownCommandCount;
        state.lastUnknownOpcode = opcode;
        Complete(opcode, Hci::STATUS_UNKNOWN_COMMAND, sink, context);
        return;
    }

    if (length < row->minimumLength)
    {
        if (row->statusEvent) Hci::SendCommandStatus(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
        else Complete(opcode, Hci::STATUS_INVALID_PARAMETERS, sink, context);
        return;
    }

    if (HandleLinkControl(state, nowNanos, opcode, padded, sink, context)) return;
    if (HandleLinkPolicy(state, opcode, padded, sink, context)) return;
    if (HandleBaseband(state, opcode, padded, length, sink, context)) return;
    if (HandleInformational(state, opcode, padded, sink, context)) return;
    if (HandleStatusParameters(opcode, padded, sink, context)) return;
    if (HandleLeAdvertising(state, opcode, padded, length, nowNanos, sink, context)) return;
    if (HandleLeScanning(state, opcode, padded, length, nowNanos, sink, context)) return;
    if (HandleLeLists(state, opcode, padded, sink, context)) return;
    if (HandleLeController(state, opcode, padded, sink, context)) return;

    if (row->statusEvent)
    {
        Hci::SendCommandStatus(opcode, Hci::STATUS_UNKNOWN_CONNECTION, sink, context);
        return;
    }

    Complete(opcode, Hci::STATUS_UNKNOWN_CONNECTION, sink, context);
}

void Hci::Poll(Hci::State& state, Types::U64 nowNanos, Hci::EventSink sink, void* context)
{
    Hci::Timers& timers = state.timers;

    if (timers.inquiryActive != 0 && nowNanos >= timers.inquiryEndNanos)
    {
        const Types::U8 status = Hci::STATUS_SUCCESS;

        timers.inquiryActive = 0;
        if (Hci::EventEnabled(state, Hci::EVENT_INQUIRY_COMPLETE)) Hci::SendEvent(Hci::EVENT_INQUIRY_COMPLETE, &status, 1, sink, context);
    }

    if (timers.pageActive != 0 && nowNanos >= timers.pageEndNanos)
    {
        timers.pageActive = 0;
        SendConnectionComplete(state, Hci::STATUS_PAGE_TIMEOUT, timers.pageAddress, sink, context);
    }

    if (timers.remoteNameActive != 0 && nowNanos >= timers.remoteNameEndNanos)
    {
        timers.remoteNameActive = 0;
        SendRemoteNameComplete(state, Hci::STATUS_PAGE_TIMEOUT, timers.remoteNameAddress, sink, context);
    }

    if (timers.leScanEndNanos != 0 && nowNanos >= timers.leScanEndNanos)
    {
        const Types::U8 event = Hci::LE_SCAN_TIMEOUT;

        timers.leScanEndNanos = 0;
        state.extendedScanEnable = 0;
        SendLeEvent(state, &event, 1, sink, context);
    }

    for (Types::U32 index = 0; index < Hci::ADVERTISING_SETS; ++index)
    {
        Hci::AdvertisingSet& set = state.advertisingSets[index];

        if (set.used == 0 || set.enabled == 0 || set.endNanos == 0 || nowNanos < set.endNanos) continue;

        Types::U8 event[6] = { Hci::LE_ADVERTISING_SET_TERMINATED, Hci::STATUS_ADVERTISING_TIMEOUT, set.handle, 0, 0, 0 };

        set.enabled = 0;
        set.endNanos = 0;
        SendLeEvent(state, event, sizeof(event), sink, context);
    }
}
