#include "ResetGate.hpp"

#include <atomic>
#include <shared_mutex>

static std::shared_mutex gGate;
static std::atomic<bool> gClosed{false};

void ResetGate::Enter()
{
    gGate.lock_shared();
}

bool ResetGate::TryEnter()
{
    return gGate.try_lock_shared();
}

void ResetGate::Leave()
{
    gGate.unlock_shared();
}

void ResetGate::Close()
{
    gGate.lock();
    gClosed.store(true, std::memory_order_release);
}

void ResetGate::Open()
{
    gClosed.store(false, std::memory_order_release);
    gGate.unlock();
}

bool ResetGate::IsClosed()
{
    return gClosed.load(std::memory_order_acquire);
}
