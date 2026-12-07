#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <vector>

#include "DxgiOutputInfo.h"

namespace esk::deskpop::engine::capture
{
    class CCaptureDevice
    {
    public:
        CCaptureDevice();

        HRESULT Initialize();
        void PrintOutputs() const;

    private:
        Microsoft::WRL::ComPtr<IDXGIAdapter> GetAdapter();

    private:
        Microsoft::WRL::ComPtr<ID3D11Device> m_pDevice;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_pContext;
        std::vector<SDxgiOutputInfo> m_outputs;
    };
} // namespace esk::deskpop::engine::capture