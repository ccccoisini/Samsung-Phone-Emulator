#include "Snapshot.hpp"

// Mac cold boots use no snapshot machinery. Explicit requests fail, never report success.
static const Snapshot::Info EMPTY_INFO = {};
Types::Status Snapshot::Initialise() { return Types::Status::Ok; }
void Snapshot::Shutdown() {}
bool Snapshot::IsInitialised() { return false; }
Types::Status Snapshot::RegisterModule(Module, Types::U32, Types::U64, SaveFunction, LoadFunction) { return Types::Status::Unsupported; }
void Snapshot::UnregisterModule(Module) {}
bool Snapshot::ModuleRegistered(Module) { return false; }
bool Snapshot::ModuleIsLive(Module) { return false; }
const char* Snapshot::ModuleName(Module) { return "disabled"; }
Types::U32 Snapshot::MissingModuleCount() { return MODULE_COUNT; }
Snapshot::Module Snapshot::MissingModuleAt(Types::U32 i) { return static_cast<Module>(i); }
Types::Status Snapshot::Save(const SaveOptions&) { return Types::Status::Unsupported; }
Types::Status Snapshot::Load(const LoadOptions&) { return Types::Status::Unsupported; }
Types::Status Snapshot::Describe(const char*, Info&) { return Types::Status::Unsupported; }
const Snapshot::Info& Snapshot::LastInfo() { return EMPTY_INFO; }
Types::U64 Snapshot::LastSaveNanos() { return 0; }
Types::U64 Snapshot::LastLoadNanos() { return 0; }
Types::U64 Snapshot::LastFileBytes() { return 0; }
const char* Snapshot::LastError() { return "snapshots are not supported by the macOS port; cold boot instead"; }
void Snapshot::ComputeDigest(Types::U32, Digest& d, bool) { d = {}; }
Types::U64 Snapshot::HashDigest(const Digest&) { return 0; }
Types::Status Snapshot::SetTrigger(Trigger, Types::U64, const char*) { return Types::Status::Unsupported; }
Snapshot::Trigger Snapshot::CurrentTrigger() { return Trigger::None; }
bool Snapshot::TriggerFired() { return false; }
void Snapshot::ResetTrigger() {}
bool Snapshot::ObserveConsole(const char*, Types::U64) { return false; }
bool Snapshot::EvaluateTrigger(Types::U64, Types::U64) { return false; }
Types::Status Snapshot::StartConsoleTap(const char*) { return Types::Status::Unsupported; }
void Snapshot::StopConsoleTap() {}
Types::U64 Snapshot::DrainConsoleTap() { return 0; }
bool Snapshot::ConsoleTapActive() { return false; }
Types::U64 Snapshot::HashBytes(Types::U64 seed, const void* bytes, Types::U64 length)
{
    const auto* data = static_cast<const Types::U8*>(bytes);
    for (Types::U64 i = 0; i < length; ++i) seed = (seed ^ data[i]) * 1099511628211ULL;
    return seed;
}
Types::Status Snapshot::CloneFile(const char*, const char*) { return Types::Status::Unsupported; }
bool Snapshot::Writer::WriteBytes(const void*, Types::U64) { failed = true; return false; }
bool Snapshot::Writer::WriteU64(Types::U64) { failed = true; return false; }
bool Snapshot::Writer::WriteU32(Types::U32) { failed = true; return false; }
bool Snapshot::Writer::Failed() const { return true; }
bool Snapshot::Reader::ReadBytes(void*, Types::U64) { failed = true; return false; }
bool Snapshot::Reader::ReadU64(Types::U64&) { failed = true; return false; }
bool Snapshot::Reader::ReadU32(Types::U32&) { failed = true; return false; }
const Types::U8* Snapshot::Reader::Take(Types::U64) { failed = true; return nullptr; }
Types::U64 Snapshot::Reader::Remaining() const { return 0; }
bool Snapshot::Reader::Failed() const { return true; }
