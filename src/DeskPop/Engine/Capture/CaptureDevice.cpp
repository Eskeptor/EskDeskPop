#include "pch.h"

#include <dxgi1_2.h>
#include <iostream>

#include "CaptureDevice.h"

namespace esk::deskpop::engine::capture
{
    CCaptureDevice::CCaptureDevice()
        : m_pDevice(nullptr)
        , m_pContext(nullptr)
    {
        m_outputs.reserve(3);
    }

    HRESULT CCaptureDevice::Initialize()
    {
        Microsoft::WRL::ComPtr<IDXGIAdapter> pAdapter = GetAdapter();
        if (pAdapter == nullptr)
        {
            return E_FAIL;
        }

        UINT nFlags = 0;
#ifdef _DEBUG
        nFlags = D3D11_CREATE_DEVICE_DEBUG;
#endif

        D3D_FEATURE_LEVEL eLevel = D3D_FEATURE_LEVEL_11_0;
        HRESULT hr = D3D11CreateDevice(
            pAdapter.Get(),
            D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,
            nFlags,
            nullptr,
            0,
            D3D11_SDK_VERSION,
            m_pDevice.GetAddressOf(),
            &eLevel,
            m_pContext.GetAddressOf()
        );
        if (FAILED(hr))
        {
            return hr;
        }
        if (eLevel != D3D_FEATURE_LEVEL_11_0)
        {
            // Direct3D Feature Level 11.0을 지원하지 않음
            return E_FAIL;
        }

        return hr;
    }

    void CCaptureDevice::PrintOutputs() const
    {
        for (const SDxgiOutputInfo& outputInfo : m_outputs)
        {
            const DXGI_OUTPUT_DESC& desc = outputInfo.desc;
            std::wcout << L"Output Device Name: " << desc.DeviceName << std::endl;
            std::wcout << L"Desktop Coordinates: (" << desc.DesktopCoordinates.left << L", " << desc.DesktopCoordinates.top
                << L") - (" << desc.DesktopCoordinates.right << L", " << desc.DesktopCoordinates.bottom << L")" << std::endl;
            std::wcout << L"Attached to Desktop: " << (desc.AttachedToDesktop ? L"Yes" : L"No") << std::endl;
            std::wcout << L"Rotation: " << desc.Rotation << std::endl;
            std::wcout << L"Monitor Handle: " << desc.Monitor << std::endl;
            std::wcout << L"-----------------------------------------" << std::endl;
        }
    }

    Microsoft::WRL::ComPtr<IDXGIAdapter> CCaptureDevice::GetAdapter()
    {
        Microsoft::WRL::ComPtr<IDXGIFactory> pFactory = nullptr;
        Microsoft::WRL::ComPtr<IDXGIAdapter> pAdaptor = nullptr;

        HRESULT hr = ::CreateDXGIFactory(__uuidof(IDXGIFactory), reinterpret_cast<void**>(pFactory.ReleaseAndGetAddressOf()));
        if (FAILED(hr))
        {
            return Microsoft::WRL::ComPtr<IDXGIAdapter>();
        }

        SIZE_T prevAdapterVMEM = 0;
        for (UINT i = 0; ; ++i)
        {
            Microsoft::WRL::ComPtr<IDXGIAdapter> curAdapter = nullptr;
            HRESULT inHr = pFactory->EnumAdapters(i, curAdapter.GetAddressOf());
            if (inHr == DXGI_ERROR_NOT_FOUND)
            {
                break;
            }
            if (FAILED(inHr))
            {
                return Microsoft::WRL::ComPtr<IDXGIAdapter>();
            }

            DXGI_ADAPTER_DESC desc;
            inHr = curAdapter->GetDesc(&desc);
            if (FAILED(inHr))
            {
                continue;
            }

            UINT nOutput = 0;
            Microsoft::WRL::ComPtr<IDXGIOutput> pOutput = nullptr;
            inHr = curAdapter->EnumOutputs(nOutput, pOutput.GetAddressOf());
            while (true)
            {
                if (inHr == DXGI_ERROR_NOT_FOUND)
                {
                    break;
                }
                if (FAILED(inHr))
                {
                    break;
                }
                DXGI_OUTPUT_DESC descOutput;
                hr = pOutput->GetDesc(&descOutput);
                if (FAILED(hr))
                {
                    return Microsoft::WRL::ComPtr<IDXGIAdapter>();
                }

                m_outputs.emplace_back(SDxgiOutputInfo{std::move(pOutput), descOutput});

                ++nOutput;
                inHr = curAdapter->EnumOutputs(nOutput, pOutput.GetAddressOf());
            }

            if (prevAdapterVMEM <= desc.DedicatedVideoMemory)
            {
                prevAdapterVMEM = desc.DedicatedVideoMemory;
                pAdaptor = curAdapter;
                continue;
            }
        }
        return pAdaptor;
    }
} // namespace esk::deskpop::engine::capture