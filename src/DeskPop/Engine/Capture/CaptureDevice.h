#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <vector>
#include <atomic>

#include "DxgiOutputInfo.h"
#include "DxgiMouseInfo.h"
#include "CaptureStatistics.h"

namespace esk::deskpop::engine::capture
{
    class CCaptureDevice
    {
    public:
        CCaptureDevice();

        HRESULT Initialize();
        HRESULT StartCapture(UINT nOutputIndex);
        bool SaveBitmap(const std::string& strFilePath, BYTE* pData, UINT nWidth, UINT nHeight, UINT nRowPitch);
        void PrintOutputs() const;

    private:
        HRESULT InitializeAdapter();
        HRESULT InitializeDevice();
        HRESULT EnumerateOutputs();
        HRESULT InitializeStagingTexture(UINT nOutputIndex);
        HRESULT CaptureFrame(UINT nOutputIndex);
        HRESULT CompositeColorCursor(BYTE* pDestination, UINT nWidth, UINT nHeight, UINT nPitch);
        HRESULT InitializeDuplication(UINT nOutputIndex);
        void ReleaseDuplication(UINT nOutputIndex);

    private:
        Microsoft::WRL::ComPtr<IDXGIAdapter> m_pAdapter;
        Microsoft::WRL::ComPtr<ID3D11Device> m_pDevice;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_pContext;
        std::vector<SDxgiOutputInfo> m_outputs;
        std::vector<BYTE> m_vOutputBuffer;
        std::atomic<bool> m_bIsCapturing;
        SDxgiMouseInfo m_stMouseInfo;
        SCaptureStatistics m_stStatistics;
    };
} // namespace esk::deskpop::engine::capture