#pragma once

#include "Types.hpp"

#include <string>
#include <vector>

namespace Ir3MslHost
{
    struct RunRequest
    {
        std::string source;
        std::string kernelName;
        Types::U32 lanes;
        Types::U32 waves;
        Types::U32 fullPerLane;
        std::vector<Types::U32> fullIn;
        std::vector<Types::U32> consts;
        std::vector<Types::U32> varyings;
        std::vector<Types::U32> params;
    };

    bool Available();
    bool Run(const RunRequest& request, std::vector<Types::U32>& fullOut, std::string& error);

    bool CompileLibrary(const std::string& source, std::string& error);
}
