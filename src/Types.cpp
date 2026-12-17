#include "Types.hpp"

const char* Types::StatusName(Types::Status status)
{
    switch (status)
    {
        case Types::Status::Ok: return "Ok";
        case Types::Status::Fault: return "Fault";
        case Types::Status::Unmapped: return "Unmapped";
        case Types::Status::Unaligned: return "Unaligned";
        case Types::Status::Permission: return "Permission";
        case Types::Status::Unsupported: return "Unsupported";
        case Types::Status::DecodeFailed: return "DecodeFailed";
        case Types::Status::OutOfMemory: return "OutOfMemory";
        case Types::Status::InvalidArgument: return "InvalidArgument";
        case Types::Status::NotFound: return "NotFound";
    }

    return "Unknown";
}
