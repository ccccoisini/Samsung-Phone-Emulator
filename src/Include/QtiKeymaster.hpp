#pragma once

#include "Types.hpp"

namespace QtiKeymaster
{
    static constexpr const char* APP_NAME = "keymaster64";

    static constexpr Types::U32 CMD_GET_VERSION = 0x200u;
    static constexpr Types::U32 CMD_SET_VERSION = 0x207u;
    static constexpr Types::U32 CMD_SPU_INIT = 0x20Du;
    static constexpr Types::U32 CMD_GET_DATE_SUPPORT = 0x215u;
    static constexpr Types::U32 CMD_SPU_SSR_RESET_FLAGS = 0x216u;
    static constexpr Types::U32 CMD_KEYMINT_CONFIGURE = 0x2116u;
    static constexpr Types::U32 CMD_KEYMINT_SET_VERSION = 0x3121u;
    static constexpr Types::U32 CMD_STRONGBOX_FIRST = 0x500u;
    static constexpr Types::U32 CMD_STRONGBOX_LAST = 0x5FFu;
    static constexpr Types::U32 CMD_STRONGBOX_KEYMINT_FIRST = 0x2700u;
    static constexpr Types::U32 CMD_STRONGBOX_KEYMINT_LAST = 0x27FFu;

    static constexpr Types::U32 API_MAJOR_VERSION = 4u;
    static constexpr Types::U32 API_MINOR_VERSION = 1u;
    static constexpr Types::U32 TA_MAJOR_VERSION = 4u;
    static constexpr Types::U32 TA_MINOR_VERSION = 0x3F4u;

    static constexpr Types::U32 SPU_INIT_REQUEST_BYTES = 0x10u;
    static constexpr Types::U32 STATUS_RESPONSE_BYTES = 8u;
    static constexpr Types::U32 VERSION_RESPONSE_BYTES = 20u;
    static constexpr Types::I32 ERROR_OK = 0;
    static constexpr Types::I32 ERROR_INVALID_ARGUMENT = -38;
    static constexpr Types::I32 ERROR_SECURE_HW_COMMUNICATION_FAILED = -49;
    static constexpr Types::I32 ERROR_HARDWARE_TYPE_UNAVAILABLE = -68;
    static constexpr Types::I32 ERROR_UNIMPLEMENTED = -100;

    bool Serve(const Types::U8* request, Types::U32 requestLength, Types::U8* response, Types::U32 capacity, Types::U32& used);

    Types::U32 ForwardedCount();
    Types::U32 UnimplementedCount();
}
