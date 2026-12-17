#include "GicBridge.hpp"

#include <array>

namespace
{
    std::array<bool, Gic::SPI_LIMIT> gSecure;
    bool gMigrated;
}

Types::Status GicBridge::Initialise()
{
    gSecure.fill(true);
    gMigrated = false;
    return Types::Status::Ok;
}

void GicBridge::Shutdown()
{
    gSecure.fill(true);
    gMigrated = false;
}

void GicBridge::SetSecure(Types::U32 interruptId, bool secure)
{
    if (interruptId >= gSecure.size()) return;
    gSecure[interruptId] = secure;
}

bool GicBridge::Secure(Types::U32 interruptId)
{
    if (interruptId >= gSecure.size()) return true;
    return gSecure[interruptId];
}

GicBridge::Domain GicBridge::Classify(Gic::Group group, bool secure)
{
    if (group == Gic::Group::Group0) return Domain::SecureGroup0;
    return secure ? Domain::SecureGroup1 : Domain::NonSecureGroup1;
}

GicBridge::Sink GicBridge::SinkOf(Domain domain)
{
    return domain == Domain::NonSecureGroup1 ? Sink::Host : Sink::Secure;
}

GicBridge::Domain GicBridge::DomainOf(Types::U32 interruptId, Gic::Group group)
{
    return Classify(group, Secure(interruptId));
}

GicBridge::Sink GicBridge::SinkOf(Types::U32 interruptId, Gic::Group group)
{
    return SinkOf(DomainOf(interruptId, group));
}

void GicBridge::Migrate()
{
    gMigrated = true;
}

bool GicBridge::Migrated()
{
    return gMigrated;
}

bool GicBridge::HostOwned(Types::U32 interruptId, Gic::Group group)
{
    return gMigrated && SinkOf(interruptId, group) == Sink::Host;
}
