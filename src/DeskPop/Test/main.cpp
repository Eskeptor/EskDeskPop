#include <iostream>
#include <Capture/CaptureDevice.h>

int main(void)
{
    using CDevice = esk::deskpop::engine::capture::CCaptureDevice;

    CDevice device;
    HRESULT hr = device.Initialize();
    if (FAILED(hr))
    {
        std::cerr << "Failed to initialize capture device. HRESULT: " << hr << std::endl;
        return -1;
    }
    device.PrintOutputs();

    hr = device.InitializeDuplication(0);
    if (FAILED(hr))
    {
        std::cerr << "Failed to initialize duplication for output 0. HRESULT: " << hr << std::endl;
        return -1;
    }

    while (true)
    {
        hr = device.CaptureFrame(0);
        if (FAILED(hr))
        {
            std::cerr << "Failed to capture frame for output 0. HRESULT: " << hr << std::endl;
            return -1;
        }
        ::Sleep(1000);
    }

    return 0;
}