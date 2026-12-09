#include "pch.h"

#include <dxgi1_2.h>
#include <iostream>

#include "CaptureDevice.h"

namespace esk::deskpop::engine::capture
{
    CCaptureDevice::CCaptureDevice()
        : m_pAdapter(nullptr)
        , m_pDevice(nullptr)
        , m_pContext(nullptr)
    {
        m_outputs.reserve(3);
    }

    HRESULT CCaptureDevice::Initialize()
    {
        HRESULT hr = InitializeAdapter();
        if (FAILED(hr))
        {
            return hr;
        }
        
        hr = InitializeDevice();
        if (FAILED(hr))
        {
            return hr;
        }

        hr = EnumerateOutputs();
        if (FAILED(hr))
        {
            return hr;
        }

        return S_OK;
    }

    HRESULT CCaptureDevice::CaptureFrame(UINT nOutputIndex)
    {
        // 프레임 획득 플로우
        //    IDXGIOutputDuplication::AcquireNextFrame
        //    IDXGIResource::QueryInterface(ID3D11Texture2D)
        //    ID311Texture2D::GetDesc()
        //    D3D11_TEXTURE2D_DESC::Width, Height, Format
        //    ID3D11DeviceContext::CopyResource (ID3D11Texture2D)
        //    ID3D11DeviceContext::Map (ID3D11Texture2D)
        //    IDXGIOutputDuplication::ReleaseFrame
    
        if (nOutputIndex >= m_outputs.size())
        {
            return E_INVALIDARG;
        }
        if (m_outputs[nOutputIndex].Duplication == nullptr)
        {
            return E_FAIL;
        }

        DXGI_OUTDUPL_FRAME_INFO frameInfo{ 0, };
        Microsoft::WRL::ComPtr<IDXGIResource> pResource = nullptr;
        HRESULT hr = m_outputs[nOutputIndex].Duplication->AcquireNextFrame(500, &frameInfo, pResource.GetAddressOf());
        if (FAILED(hr))
        {
            return hr;
        }

        Microsoft::WRL::ComPtr<ID3D11Texture2D> pTexture = nullptr;
        hr = pResource.As(&pTexture);
        if (FAILED(hr))
        {
            HRESULT inHr = m_outputs[nOutputIndex].Duplication->ReleaseFrame();
            std::wcout << L"ReleaseFrame HRESULT: " << std::hex << inHr << std::endl;
            return hr;
        }

        D3D11_TEXTURE2D_DESC descTexture;
        pTexture->GetDesc(&descTexture);

        std::wcout
            << L"Width: " << descTexture.Width << std::endl
            << L"Height: " << descTexture.Height << std::endl
            << L"Format: " << descTexture.Format << std::endl
            << L"Usage: " << descTexture.Usage << std::endl
            << L"CPUAccessFlags: " << descTexture.CPUAccessFlags << std::endl
            << L"BindFlags: " << descTexture.BindFlags << std::endl;

        D3D11_TEXTURE2D_DESC descStaging = descTexture;
        descStaging.Usage = D3D11_USAGE_STAGING;
        descStaging.BindFlags = 0;
        descStaging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        descStaging.MiscFlags = 0;

        Microsoft::WRL::ComPtr<ID3D11Texture2D> pStagingTexture = nullptr;
        hr = m_pDevice->CreateTexture2D(&descStaging, nullptr, pStagingTexture.GetAddressOf());
        if (FAILED(hr))
        {
            m_outputs[nOutputIndex].Duplication->ReleaseFrame();
            return hr;
        }

        m_pContext->CopyResource(pStagingTexture.Get(), pTexture.Get());

        D3D11_MAPPED_SUBRESOURCE mappedResource;
        hr = m_pContext->Map(pStagingTexture.Get(), 0, D3D11_MAP_READ, 0, &mappedResource);
        if (FAILED(hr))
        {
            m_outputs[nOutputIndex].Duplication->ReleaseFrame();
            return hr;
        }
        //BYTE* pRow = static_cast<BYTE*>(mappedResource.pData) + (descTexture.Height / 2) * mappedResource.RowPitch;
        //BYTE* pPixel = pRow + (descTexture.Width / 2) * 4; // Assuming DXGI_FORMAT_B8G8R8A8_UNORM
        //std::wcout << L"Pixel at center (BGR): (" << static_cast<int>(pPixel[0]) << L", " << static_cast<int>(pPixel[1]) << L", " << static_cast<int>(pPixel[2]) << L")" << std::endl;

        {
            BYTE* pData = static_cast<BYTE*>(mappedResource.pData);

            BYTE minValue = 255;
            BYTE maxValue = 0;
            UINT nonZeroCount = 0;

            for (UINT y = 0; y < descTexture.Height; ++y)
            {
                BYTE* pRow = pData + y * mappedResource.RowPitch;

                for (UINT x = 0; x < descTexture.Width; ++x)
                {
                    BYTE* pPixel = pRow + x * 4;

                    for (UINT c = 0; c < 3; ++c)
                    {
                        minValue = min(minValue, pPixel[c]);
                        maxValue = max(maxValue, pPixel[c]);

                        if (pPixel[c] != 0)
                            ++nonZeroCount;
                    }
                }
            }

            std::wcout
                << L"\n========== Capture Result ==========" << std::endl
                << L"AccumulatedFrames: "
                << frameInfo.AccumulatedFrames << std::endl
                << L"LastPresentTime: "
                << frameInfo.LastPresentTime.QuadPart << std::endl
                << L"LastMouseUpdateTime: "
                << frameInfo.LastMouseUpdateTime.QuadPart << std::endl
                << L"PointerShapeBufferSize: "
                << frameInfo.PointerShapeBufferSize << std::endl
                << L"Width: " << descTexture.Width << std::endl
                << L"Height: " << descTexture.Height << std::endl
                << L"RowPitch: " << mappedResource.RowPitch << std::endl
                << L"Min Value: " << static_cast<int>(minValue) << std::endl
                << L"Max Value: " << static_cast<int>(maxValue) << std::endl
                << L"Non-zero Pixels: " << nonZeroCount << std::endl;
        }

        m_pContext->Unmap(pStagingTexture.Get(), 0);

        m_outputs[nOutputIndex].Duplication->ReleaseFrame();
        return S_OK;
    }

    HRESULT CCaptureDevice::InitializeDuplication(UINT nOutputIndex)
    {
        if (nOutputIndex >= m_outputs.size())
        {
            return E_INVALIDARG;
        }
        if (m_outputs[nOutputIndex].Duplication != nullptr)
        {
            return S_OK;
        }
        if (!m_outputs[nOutputIndex].Desc.AttachedToDesktop)
        {
            return DXGI_ERROR_NOT_CURRENTLY_AVAILABLE;
        }
        Microsoft::WRL::ComPtr<IDXGIOutputDuplication> pDuplication = nullptr;
        HRESULT hr = m_outputs[nOutputIndex].Output1->DuplicateOutput(m_pDevice.Get(), pDuplication.GetAddressOf());
        if (FAILED(hr))
        {
            return hr;
        }
        m_outputs[nOutputIndex].Duplication = std::move(pDuplication);
        return S_OK;
    }

    void CCaptureDevice::PrintOutputs() const
    {
        for (const SDxgiOutputInfo& outputInfo : m_outputs)
        {
            const DXGI_OUTPUT_DESC& desc = outputInfo.Desc;
            std::wcout << L"Output Device Name: " << desc.DeviceName << std::endl;
            std::wcout << L"Desktop Coordinates: (" << desc.DesktopCoordinates.left << L", " << desc.DesktopCoordinates.top
                << L") - (" << desc.DesktopCoordinates.right << L", " << desc.DesktopCoordinates.bottom << L")" << std::endl;
            std::wcout << L"Attached to Desktop: " << (desc.AttachedToDesktop ? L"Yes" : L"No") << std::endl;
            std::wcout << L"Rotation: " << desc.Rotation << std::endl;
            std::wcout << L"Monitor Handle: " << desc.Monitor << std::endl;
            std::wcout << L"-----------------------------------------" << std::endl;
        }
    }

    HRESULT CCaptureDevice::InitializeAdapter()
    {
        Microsoft::WRL::ComPtr<IDXGIFactory1> pFactory = nullptr;
        Microsoft::WRL::ComPtr<IDXGIAdapter> pAdaptor = nullptr;

        HRESULT hr = ::CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(pFactory.ReleaseAndGetAddressOf()));
        if (FAILED(hr))
        {
            return hr;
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
                return inHr;
            }

            DXGI_ADAPTER_DESC desc;
            inHr = curAdapter->GetDesc(&desc);
            if (FAILED(inHr))
            {
                continue;
            }
            if (prevAdapterVMEM <= desc.DedicatedVideoMemory)
            {
                prevAdapterVMEM = desc.DedicatedVideoMemory;
                pAdaptor = curAdapter;
            }
        }

        m_pAdapter = pAdaptor;
        return m_pAdapter ? S_OK : DXGI_ERROR_NOT_FOUND;
    }

    HRESULT CCaptureDevice::InitializeDevice()
    {
        if (m_pAdapter == nullptr)
        {
            return E_FAIL;
        }

        UINT nFlags = 0;
#ifdef _DEBUG
        nFlags = D3D11_CREATE_DEVICE_DEBUG;
#endif

        D3D_FEATURE_LEVEL eLevel = D3D_FEATURE_LEVEL_11_0;
        HRESULT hr = D3D11CreateDevice(
            m_pAdapter.Get(),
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
        return S_OK;
    }

    HRESULT CCaptureDevice::EnumerateOutputs()
    {
        if (m_pAdapter == nullptr)
        {
            return E_FAIL;
        }

        m_outputs.clear();

        UINT nOutput = 0;
        Microsoft::WRL::ComPtr<IDXGIOutput> pOutput = nullptr;
        HRESULT hr = m_pAdapter->EnumOutputs(nOutput, pOutput.GetAddressOf());
        while (true)
        {
            if (hr == DXGI_ERROR_NOT_FOUND)
            {
                break;
            }
            if (FAILED(hr))
            {
                return hr;
            }
            Microsoft::WRL::ComPtr<IDXGIOutput1> pOutput1 = nullptr;
            hr = pOutput.As(&pOutput1);
            if (FAILED(hr))
            {
                return hr;
            }

            DXGI_OUTPUT_DESC descOutput;
            hr = pOutput->GetDesc(&descOutput);
            if (FAILED(hr))
            {
                return hr;
            }

            m_outputs.emplace_back(SDxgiOutputInfo{ std::move(pOutput), std::move(pOutput1), nullptr, descOutput });

            ++nOutput;
            hr = m_pAdapter->EnumOutputs(nOutput, pOutput.GetAddressOf());
        }

        return S_OK;
    }

    
} // namespace esk::deskpop::engine::capture