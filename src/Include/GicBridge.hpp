#pragma once

#include "Types.hpp"
#include "Gic.hpp"

namespace GicBridge
{
    enum class Domain : Types::U8
    {
        SecureGroup0 = 0,
        SecureGroup1 = 1,
        NonSecureGroup1 = 2
    };

    enum class Sink : Types::U8
    {
        Secure = 0,
        Host = 1
    };

    Types::Status Initialise();
    void Shutdown();

    void SetSecure(Types::U32 interruptId, bool secure);
    bool Secure(Types::U32 interruptId);

    Domain Classify(Gic::Group group, bool secure);
    Sink SinkOf(Domain domain);

    Domain DomainOf(Types::U32 interruptId, Gic::Group group);
    Sink SinkOf(Types::U32 interruptId, Gic::Group group);

    void Migrate();
    bool Migrated();

    bool HostOwned(Types::U32 interruptId, Gic::Group group);
}
