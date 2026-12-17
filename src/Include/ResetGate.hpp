#pragma once

namespace ResetGate
{
    void Enter();
    bool TryEnter();
    void Leave();

    void Close();
    void Open();
    bool IsClosed();
}
