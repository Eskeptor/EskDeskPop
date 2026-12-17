#include "pch.h"

#include <dxgi1_2.h>
#include <iostream>
#include <Windows.h>
#include <fstream>
#include <format>
#include <chrono>

#include "CaptureDevice.h"

namespace esk::deskpop::engine::capture
{
    CCaptureDevice::CCaptureDevice()
        : m_pAdapter(nullptr)
        , m_pDevice(nullptr)
        , m_pContext(nullptr)
        , m_bIsCapturing(false)
        , m_stMouseInfo{}
        , m_stStatistics{ 0, }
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

    HRESULT CCaptureDevice::StartCapture(UINT nOutputIndex)
    {
        using sclock = std::chrono::steady_clock;

        if (m_bIsCapturing.load())
        {
            return E_FAIL; // 이미 캡처 중인 경우
        }
        if (nOutputIndex >= m_outputs.size())
        {
            return E_INVALIDARG;
        }

        HRESULT hr = InitializeDuplication(nOutputIndex);
        if (FAILED(hr))
        {
            return hr;
        }

        sclock::time_point startTime = sclock::now();
        sclock::time_point measureStartTime = startTime;
        m_stStatistics.AcquireFrameCount = 0;
        m_stStatistics.DesktopImageFrameCount = 0;

        m_bIsCapturing.store(true);
        while (true)
        {
            if (!m_bIsCapturing.load())
            {
                hr = S_OK;
                break;
            }

            hr = CaptureFrame(nOutputIndex);
            if (hr == DXGI_ERROR_WAIT_TIMEOUT)
            {
                continue;
            }
            if (hr == DXGI_ERROR_ACCESS_LOST)
            {
                std::wcout << L"Access lost for output " << nOutputIndex << L". Reinitializing duplication..." << std::endl;
                ReleaseDuplication(nOutputIndex);
                hr = InitializeDuplication(nOutputIndex);
                if (FAILED(hr))
                {
                    std::cerr << "Failed to reinitialize duplication for output " << nOutputIndex << ". HRESULT: " << hr << std::endl;
                    break;
                }
                continue;
            }
            if (FAILED(hr))
            {
                std::cerr << "Failed to capture frame for output " << nOutputIndex << ". HRESULT: " << hr << std::endl;
                break;
            }

            sclock::time_point currentTime = sclock::now();
            double dElapsed = std::chrono::duration<double>(currentTime - measureStartTime).count();
            if (dElapsed >= 1.0)
            {
                double dAcquireFPS = m_stStatistics.AcquireFrameCount / dElapsed;
                double dDesktopImageFPS = m_stStatistics.DesktopImageFrameCount / dElapsed;
                std::wcout << L"Acquire FPS: " << dAcquireFPS << L", Desktop Image FPS: " << dDesktopImageFPS << std::endl;
                m_stStatistics.AcquireFrameCount = 0;
                m_stStatistics.DesktopImageFrameCount = 0;
                measureStartTime = currentTime;
            }
        }
        m_bIsCapturing.store(false);
        return hr;
    }

    bool CCaptureDevice::SaveBitmap(
        const std::string& strFilePath,
        BYTE* pData,
        UINT nWidth,
        UINT nHeight,
        UINT nRowPitch)
    {
        if (strFilePath.empty())
        {
            return false;
        }
        if (pData == nullptr ||
            nWidth == 0 ||
            nHeight == 0 ||
            nRowPitch == 0)
        {
            return false;
        }

        std::ofstream file(strFilePath, std::ios::binary);
        if (!file.is_open())
        {
            return false;
        }
        
        BITMAPFILEHEADER fileHeader{ 0, };
        fileHeader.bfType = 0x4D42; // 'BM'
        fileHeader.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        fileHeader.bfSize = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) +
            static_cast<uint64_t>(static_cast<DWORD>(nWidth)) * nHeight * 4;
        file.write(reinterpret_cast<const char*>(&fileHeader), sizeof(BITMAPFILEHEADER));

        BITMAPINFOHEADER infoHeader{ 0, };
        infoHeader.biSize = sizeof(BITMAPINFOHEADER);
        infoHeader.biWidth = nWidth;
        infoHeader.biHeight = nHeight;
        infoHeader.biPlanes = 1;
        infoHeader.biBitCount = 32; // Assuming 32 bits per pixel (BGRA)
        infoHeader.biCompression = BI_RGB;
        infoHeader.biSizeImage = nWidth * nHeight * 4;
        file.write(reinterpret_cast<const char*>(&infoHeader), sizeof(BITMAPINFOHEADER));

        UINT rowSize = nWidth * 4;
        std::vector<BYTE> rowBuffer(rowSize);
        for (int y = nHeight - 1; y >= 0; --y)
        {
            BYTE* pRow = pData + y * nRowPitch;
            ::memcpy_s(rowBuffer.data(), rowSize, pRow, rowSize);
            file.write(reinterpret_cast<const char*>(rowBuffer.data()), rowSize);
        }
        file.close();

        return file.good();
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

            m_outputs.emplace_back(SDxgiOutputInfo{ std::move(pOutput), std::move(pOutput1), nullptr, nullptr, descOutput });

            ++nOutput;
            hr = m_pAdapter->EnumOutputs(nOutput, pOutput.GetAddressOf());
        }

        return S_OK;
    }

    HRESULT CCaptureDevice::InitializeStagingTexture(UINT nOutputIndex)
    {
        if (nOutputIndex >= m_outputs.size())
        {
            return E_INVALIDARG;
        }

        SDxgiOutputInfo* pOutputInfo = &m_outputs[nOutputIndex];
        if (pOutputInfo->StagingTexture != nullptr)
        {
            return S_OK;
        }
        if (pOutputInfo->Duplication == nullptr)
        {
            return E_FAIL;
        }
        
        DXGI_OUTDUPL_DESC descDuplication{};
        pOutputInfo->Duplication->GetDesc(&descDuplication);
        if (descDuplication.ModeDesc.Width == 0 ||
            descDuplication.ModeDesc.Height == 0)
        {
            return E_FAIL;
        }
        
        D3D11_TEXTURE2D_DESC descStaging{};
        descStaging.Width = descDuplication.ModeDesc.Width;
        descStaging.Height = descDuplication.ModeDesc.Height;
        descStaging.MipLevels = 1;
        descStaging.ArraySize = 1;
        descStaging.Format = descDuplication.ModeDesc.Format;
        descStaging.SampleDesc.Count = 1;
        descStaging.SampleDesc.Quality = 0;
        descStaging.Usage = D3D11_USAGE_STAGING;
        descStaging.BindFlags = 0;
        descStaging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        descStaging.MiscFlags = 0;
        
        HRESULT hr = m_pDevice->CreateTexture2D(&descStaging, nullptr, pOutputInfo->StagingTexture.GetAddressOf());
        return hr;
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

        SDxgiOutputInfo* pCurOutput = &m_outputs[nOutputIndex];
        if (pCurOutput->Duplication == nullptr)
        {
            return E_FAIL;
        }

        DXGI_OUTDUPL_FRAME_INFO frameInfo{ 0, };
        Microsoft::WRL::ComPtr<IDXGIResource> pResource = nullptr;
        HRESULT hr = pCurOutput->Duplication->AcquireNextFrame(500, &frameInfo, pResource.GetAddressOf());
        if (FAILED(hr))
        {
            return hr;
        }
        ++m_stStatistics.AcquireFrameCount;
        if (frameInfo.LastMouseUpdateTime.QuadPart != 0)
        {
            m_stMouseInfo.CursorPosition = frameInfo.PointerPosition.Position;
            m_stMouseInfo.CursorVisible = frameInfo.PointerPosition.Visible;
            m_stMouseInfo.LastMouseUpdateTime = frameInfo.LastMouseUpdateTime;
        }
        if (frameInfo.PointerShapeBufferSize != 0)
        {
            const UINT requiredSize = frameInfo.PointerShapeBufferSize;
            if (m_stMouseInfo.ShapeBuffer.size() < requiredSize)
            {
                m_stMouseInfo.ShapeBuffer.resize(requiredSize);
            }
            UINT bufferSize = static_cast<UINT>(m_stMouseInfo.ShapeBuffer.size());
            hr = pCurOutput->Duplication->GetFramePointerShape(
                bufferSize,
                m_stMouseInfo.ShapeBuffer.data(),
                &bufferSize,
                &m_stMouseInfo.ShapeInfo);

            if (SUCCEEDED(hr))
            {
                m_stMouseInfo.ShapeBufferSize = bufferSize;
                m_stMouseInfo.IsEnableShape = true;
            }
            else if (hr == DXGI_ERROR_MORE_DATA)
            {
                // 나중에 처리하기
            }
        }

        Microsoft::WRL::ComPtr<ID3D11Texture2D> pTexture = nullptr;
        hr = pResource.As(&pTexture);
        if (FAILED(hr))
        {
            HRESULT inHr = pCurOutput->Duplication->ReleaseFrame();
            std::wcout << L"ReleaseFrame HRESULT: " << std::hex << inHr << std::endl;
            return hr;
        }

        D3D11_TEXTURE2D_DESC descTexture;
        pTexture->GetDesc(&descTexture);

#ifdef TEST_OUTPUT_DESC
        std::wcout
            << L"Width: " << descTexture.Width << std::endl
            << L"Height: " << descTexture.Height << std::endl
            << L"Format: " << descTexture.Format << std::endl
            << L"Usage: " << descTexture.Usage << std::endl
            << L"CPUAccessFlags: " << descTexture.CPUAccessFlags << std::endl
            << L"BindFlags: " << descTexture.BindFlags << std::endl;
#endif

        if (pCurOutput->StagingTexture == nullptr)
        {
            pCurOutput->Duplication->ReleaseFrame();
            return E_FAIL;
        }
        const UINT nWidth = descTexture.Width;
        const UINT nHeight = descTexture.Height;
        const size_t nOutputPitch = static_cast<size_t>(nWidth) * 4;
        const size_t nOutputSize = nOutputPitch * nHeight;
        if (frameInfo.LastPresentTime.QuadPart != 0)
        {
            ++m_stStatistics.DesktopImageFrameCount;

            D3D11_TEXTURE2D_DESC descStaging{};
            pCurOutput->StagingTexture->GetDesc(&descStaging);
            if (descStaging.Width != descTexture.Width ||
                descStaging.Height != descTexture.Height ||
                descStaging.Format != descTexture.Format)
            {
                pCurOutput->Duplication->ReleaseFrame();
                return E_FAIL;
            }

#ifdef TEST_OUTPUT_FREAME_INFO
            static std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();
            std::chrono::steady_clock::time_point currentTime = std::chrono::steady_clock::now();
            double dElapsed = std::chrono::duration<double>(currentTime - startTime).count();
            if (dElapsed >= 1.0)
            {
                std::cout
                    << "AccumulatedFrames: " << frameInfo.AccumulatedFrames
                    << ", LastPresentTime: " << frameInfo.LastPresentTime.QuadPart
                    << ", LastMouseUpdateTime: " << frameInfo.LastMouseUpdateTime.QuadPart
                    << std::endl;
                startTime = currentTime;
            }
#endif
            m_pContext->CopyResource(pCurOutput->StagingTexture.Get(), pTexture.Get());

            D3D11_MAPPED_SUBRESOURCE mappedResource;
            hr = m_pContext->Map(pCurOutput->StagingTexture.Get(), 0, D3D11_MAP_READ, 0, &mappedResource);
            if (FAILED(hr))
            {
                pCurOutput->Duplication->ReleaseFrame();
                return hr;
            }
            
            if (pCurOutput->DesktopBuffer.size() != nOutputSize)
            {
                pCurOutput->DesktopBuffer.resize(nOutputSize);
            }
            const BYTE* pSource = static_cast<const BYTE*>(mappedResource.pData);
            for (UINT y = 0; y < nHeight; ++y)
            {
                const BYTE* pSrcRow = pSource + static_cast<size_t>(y) * mappedResource.RowPitch;
                BYTE* pDstRow = pCurOutput->DesktopBuffer.data() + static_cast<size_t>(y) * nOutputPitch;
                errno_t err = ::memcpy_s(pDstRow, nOutputPitch, pSrcRow, nOutputPitch);
                if (err != 0)
                {
                    m_pContext->Unmap(pCurOutput->StagingTexture.Get(), 0);
                    pCurOutput->Duplication->ReleaseFrame();
                    return E_FAIL;
                }
            }
            pCurOutput->HasDesktopFrame = true;
            m_pContext->Unmap(pCurOutput->StagingTexture.Get(), 0);
        }
        if (!pCurOutput->HasDesktopFrame)
        {
            pCurOutput->Duplication->ReleaseFrame();
            return S_FALSE;
        }
        pCurOutput->OutputBuffer = pCurOutput->DesktopBuffer;
        
        // 이 지점에서는 hr이 FAILED 이더라도 Unmap을 호출해야 하므로, Unmap 호출 후 hr을 반환하도록 한다.
        hr = CompositeColorCursor(pCurOutput, pCurOutput->OutputBuffer.data(), nWidth, nHeight, static_cast<UINT>(nOutputPitch));

#ifdef TEST_FRAME_SAVE
        // 테스트를 위한 Bitmap 저장
        {
            clock_t currentTime = clock();
            BYTE* pData = pCurOutput->OutputBuffer.data();
            std::string strFileName = std::format("CapturedFrame_{}.bmp", currentTime);
            SaveBitmap(strFileName, pData, nWidth, nHeight, nOutputPitch);
        }
#endif

        pCurOutput->Duplication->ReleaseFrame();
        return hr;
    }

    HRESULT CCaptureDevice::CompositeColorCursor(SDxgiOutputInfo* pCurOutput, BYTE* pDestination, UINT nWidth, UINT nHeight, UINT nPitch)
    {
        if (pCurOutput == nullptr ||
            pDestination == nullptr ||
            nWidth == 0 ||
            nHeight == 0 ||
            nPitch == 0)
        {
            return E_INVALIDARG;
        }
        if (!m_stMouseInfo.IsEnableShape ||
            !m_stMouseInfo.CursorVisible)
        {
            return S_FALSE;
        }
        if (m_stMouseInfo.ShapeInfo.Type != DXGI_OUTDUPL_POINTER_SHAPE_TYPE_COLOR)
        {
            return S_FALSE;
        }

        const UINT nCursorWidth = m_stMouseInfo.ShapeInfo.Width;
        const UINT nCursorHeight = m_stMouseInfo.ShapeInfo.Height;
        const UINT nCursorPitch = m_stMouseInfo.ShapeInfo.Pitch;
        const BYTE* pCursorBuffer = m_stMouseInfo.ShapeBuffer.data();
        if (pCursorBuffer == nullptr)
        {
            return E_FAIL;
        }
        if (nCursorWidth == 0 ||
            nCursorHeight == 0 ||
            nCursorPitch < static_cast<size_t>(nCursorWidth) * 4)
        {
            return E_FAIL;
        }
        const size_t nRequiredSize = static_cast<size_t>(nCursorPitch) * nCursorHeight;
        if (m_stMouseInfo.ShapeBufferSize < nRequiredSize)
        {
            return E_FAIL;
        }
        if (nPitch < static_cast<size_t>(nWidth) * 4)
        {
            return E_INVALIDARG;
        }

        const LONG nCursorLeft = m_stMouseInfo.CursorPosition.x - pCurOutput->Desc.DesktopCoordinates.left - m_stMouseInfo.ShapeInfo.HotSpot.x;
        const LONG nCursorTop = m_stMouseInfo.CursorPosition.y - pCurOutput->Desc.DesktopCoordinates.top - m_stMouseInfo.ShapeInfo.HotSpot.y;
        const LONG nSrcLeft = max(0, -nCursorLeft);
        const LONG nSrcTop = max(0, -nCursorTop);
        const LONG nDstLeft = max(0, nCursorLeft);
        const LONG nDstTop = max(0, nCursorTop);
        const LONG nCopyWidth = min(static_cast<LONG>(nCursorWidth) - nSrcLeft, static_cast<LONG>(nWidth) - nDstLeft);
        const LONG nCopyHeight = min(static_cast<LONG>(nCursorHeight) - nSrcTop, static_cast<LONG>(nHeight) - nDstTop);

        if (nCopyWidth <= 0 ||
            nCopyHeight <= 0)
        {
            return S_FALSE;
        }
        for (LONG y = 0; y < nCopyHeight; ++y)
        {
            const size_t nCursorOffset = static_cast<size_t>(nSrcTop + y) * nCursorPitch + static_cast<size_t>(nSrcLeft) * 4;
            const BYTE* pCursorRow = pCursorBuffer + nCursorOffset;
            const size_t nDestOffset = static_cast<size_t>(nDstTop + y) * nPitch + static_cast<size_t>(nDstLeft) * 4;
            BYTE* pDestRow = pDestination + nDestOffset;
            for (LONG x = 0; x < nCopyWidth; ++x)
            {
                const BYTE* pSource = pCursorRow + x * 4;
                BYTE* pDest = pDestRow + x * 4;
                const BYTE nAlpha = pSource[3];
                if (nAlpha == 0)
                {
                    continue;
                }
                if (nAlpha == 255)
                {
                    pDest[0] = pSource[0];
                    pDest[1] = pSource[1];
                    pDest[2] = pSource[2];
                    continue;
                }
                const UINT nInvAlpha = 255 - nAlpha;
                pDest[0] = static_cast<BYTE>((pSource[0] * nAlpha + pDest[0] * nInvAlpha + 127) / 255);
                pDest[1] = static_cast<BYTE>((pSource[1] * nAlpha + pDest[1] * nInvAlpha + 127) / 255);
                pDest[2] = static_cast<BYTE>((pSource[2] * nAlpha + pDest[2] * nInvAlpha + 127) / 255);
            }
        }

        return S_OK;
    }

    HRESULT CCaptureDevice::InitializeDuplication(UINT nOutputIndex)
    {
        if (nOutputIndex >= m_outputs.size())
        {
            return E_INVALIDARG;
        }
        SDxgiOutputInfo* pCurOutput = &m_outputs[nOutputIndex];
        if (pCurOutput->Duplication != nullptr)
        {
            return S_OK;
        }
        if (!pCurOutput->Desc.AttachedToDesktop)
        {
            return DXGI_ERROR_NOT_CURRENTLY_AVAILABLE;
        }
        Microsoft::WRL::ComPtr<IDXGIOutputDuplication> pDuplication = nullptr;
        HRESULT hr = pCurOutput->Output1->DuplicateOutput(m_pDevice.Get(), pDuplication.GetAddressOf());
        if (FAILED(hr))
        {
            return hr;
        }
        pCurOutput->Duplication = std::move(pDuplication);

        hr = InitializeStagingTexture(nOutputIndex);
        if (FAILED(hr))
        {
            pCurOutput->Duplication.Reset();
            return hr;
        }

        return hr;
    }

    void CCaptureDevice::ReleaseDuplication(UINT nOutputIndex)
    {
        if (nOutputIndex >= m_outputs.size())
        {
            return;
        }
        SDxgiOutputInfo* pCurOutput = &m_outputs[nOutputIndex];
        if (pCurOutput->Duplication == nullptr)
        {
            return;
        }
        pCurOutput->Duplication.Reset();
        pCurOutput->StagingTexture.Reset();
    }
} // namespace esk::deskpop::engine::capture