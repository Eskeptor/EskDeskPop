#pragma once

#include <d3d11.h>
#include <dxgi1_2.h>      // IDXGIOutputDuplication
#include <wrl/client.h>   // Microsoft::WRL::ComPtr
#include <vector>

namespace esk::deskpop::engine::capture
{
    struct SDxgiOutputInfo
    {
        Microsoft::WRL::ComPtr<IDXGIOutput> Output;
        Microsoft::WRL::ComPtr<IDXGIOutput1> Output1;
        Microsoft::WRL::ComPtr<IDXGIOutputDuplication> Duplication;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> StagingTexture;
        DXGI_OUTPUT_DESC Desc;
        std::vector<BYTE> OutputBuffer;
        std::vector<BYTE> DesktopBuffer;
        bool HasDesktopFrame = false;
    };
} // namespace esk::deskpop::engine::capture

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0602 // Windows 8
#endif