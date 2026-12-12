#pragma once

#include <cstdint>

namespace esk::deskpop::engine::capture
{
    struct SCaptureStatistics
    {
        int64_t AcquireFrameCount = 0;
        int64_t DesktopImageFrameCount = 0;
    };
} // namespace esk::deskpop::engine::capture

