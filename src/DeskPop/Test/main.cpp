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
    device.StartCapture(0);

    return 0;
}