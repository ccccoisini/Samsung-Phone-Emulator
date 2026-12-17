#include "ConsoleInput.hpp"

#include "ResetGate.hpp"
#include "Types.hpp"
#include "Uart.hpp"

#include <atomic>
#include <chrono>
#include <fcntl.h>
#include <poll.h>
#include <thread>
#include <unistd.h>

static constexpr int POLL_INTERVAL_MS = 50;
static constexpr Types::U32 READ_CHUNK_BYTES = 256;

static std::atomic<bool> running{false};
static std::thread worker;
static int descriptor = -1;

static void Forward(const Types::U8* bytes, Types::U32 count)
{
    Types::U32 sent = 0;
    while (sent < count && running.load())
    {
        ResetGate::Enter();
        const Types::U32 accepted = Uart::PushReceive(bytes + sent, count - sent);
        ResetGate::Leave();
        sent += accepted;
        if (accepted == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

static void Pump()
{
    Types::U8 buffer[READ_CHUNK_BYTES];
    while (running.load())
    {
        pollfd request = { descriptor, POLLIN, 0 };
        if (poll(&request, 1, POLL_INTERVAL_MS) <= 0) continue;
        const ssize_t length = read(descriptor, buffer, sizeof(buffer));
        if (length > 0) Forward(buffer, static_cast<Types::U32>(length));
    }
}

bool ConsoleInput::Start(const char* path)
{
    if (!path || running.load()) return false;
    descriptor = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (descriptor < 0) return false;
    running.store(true);
    worker = std::thread(Pump);
    return true;
}

void ConsoleInput::Stop()
{
    if (!running.exchange(false)) return;
    if (worker.joinable()) worker.join();
    close(descriptor);
    descriptor = -1;
}
