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
        HRESULT CaptureFrame(UINT nOutputIndex);
        HRESULT InitializeDuplication(UINT nOutputIndex);
        bool SaveBitmap(const std::string& strFilePath, BYTE* pData, UINT nWidth, UINT nHeight, UINT nRowPitch);
        void PrintOutputs() const;

    private:
        HRESULT InitializeAdapter();
        HRESULT InitializeDevice();
        HRESULT EnumerateOutputs();
        HRESULT InitializeStagingTexture(UINT nOutputIndex);

    private:
        Microsoft::WRL::ComPtr<IDXGIAdapter> m_pAdapter;
        Microsoft::WRL::ComPtr<ID3D11Device> m_pDevice;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_pContext;
        std::vector<SDxgiOutputInfo> m_outputs;
    };
} // namespace esk::deskpop::engine::capture