#pragma once

#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>   // Microsoft::WRL::ComPtr
#include <vector>

namespace esk::deskpop::engine::capture
{
    struct SDxgiMouseInfo
    {
        POINT CursorPosition{};
        bool CursorVisible = false;
        UINT ShapeBufferSize = 0;
        DXGI_OUTDUPL_POINTER_SHAPE_INFO ShapeInfo{};
        std::vector<BYTE> ShapeBuffer;
        LARGE_INTEGER LastMouseUpdateTime{};
        bool IsEnableShape = false;
    };
} // namespace esk::deskpop::engine::capture

