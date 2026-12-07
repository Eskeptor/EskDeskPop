#pragma once

#include <d3d11.h>
#include <wrl/client.h>

namespace esk::deskpop::engine::capture
{
    struct SDxgiOutputInfo
    {
        Microsoft::WRL::ComPtr<IDXGIOutput> pOutput;
        DXGI_OUTPUT_DESC desc;
    };
} // namespace esk::deskpop::engine::capture