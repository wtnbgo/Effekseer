# EffekseerRendererSDLGPU

Renderer for the GPU API of SDL3 (`SDL_gpu.h`). It depends only on SDL3 and Effekseer
(`Effekseer` + `EffekseerRendererCommon`), so an application that already draws with SDL_GPU
can put effects into its own render targets and command buffers.

Build it with `-DBUILD_SDLGPU=ON`. SDL3 is taken from an existing `SDL3::SDL3` /
`SDL3::SDL3-static` target, or found with `find_package(SDL3 CONFIG)`.

## Usage

```cpp
#include <EffekseerRendererSDLGPU.h>

auto graphicsDevice = EffekseerRendererSDLGPU::CreateGraphicsDevice(sdlGpuDevice);
auto renderer = EffekseerRendererSDLGPU::Renderer::Create(graphicsDevice, 8000);
auto manager = Effekseer::Manager::Create(8000);
manager->SetSpriteRenderer(renderer->CreateSpriteRenderer());
// ... ribbon / ring / model / track renderers, texture and model loaders as usual

// every frame, outside of any SDL_GPU pass
EffekseerRendererSDLGPU::RenderTarget target;
target.Color = colorTexture;            // SDL_GPU_TEXTUREUSAGE_COLOR_TARGET
target.ColorFormat = colorFormat;
target.Width = width;
target.Height = height;
target.Depth = depthTexture;            // optional
target.DepthFormat = depthFormat;
target.ClearDepth = true;

renderer->SetCommandBuffer(commandBuffer);   // the application submits it
renderer->SetRenderTarget(target);
renderer->SetProjectionMatrix(projection);   // D3D-style clip space (z: 0..1)
renderer->SetCameraMatrix(camera);
renderer->BeginRendering();
manager->Draw();
renderer->EndRendering();
```

SDL_GPU does not allow copies inside a render pass, while Effekseer updates its vertex
buffers between draws. The renderer therefore records the draws of a frame and emits them in
`EndRendering` (and before a distortion callback) as one copy pass with the uploads, followed
by one render pass. The color target is loaded and stored, never cleared.

Textures and models created by the loaders are uploaded at the next `EndRendering`, or earlier
with `EffekseerRendererSDLGPU::FlushUploads`. Textures owned by the application (for
`SetBackground` or `SetDepth`) can be wrapped with `EffekseerRendererSDLGPU::CreateTexture`.

## Shaders

The built-in shaders are the DX11 HLSL (`EffekseerRendererDX11/.../Shader/*.fx`) compiled to
SPIR-V and DXIL with the resource bindings SDL_GPU expects, plus MSL converted from that SPIR-V. The generated headers in
`EffekseerRendererSDLGPU/ShaderHeader/` are committed; regenerate them with

```
python EffekseerRendererSDLGPU/compile.py
```

which needs `dxc` and `spirv-cross` (Vulkan SDK; `VULKAN_SDK` or `PATH`). Where `dxc` is not
available (macOS), `python EffekseerRendererSDLGPU/compile.py --msl-only` keeps the SPIR-V / DXIL
already in the headers and regenerates only the MSL from that SPIR-V (needs `spirv-cross`).
The format is chosen at run time from `SDL_GetGPUShaderFormats` (Vulkan: SPIR-V,
Direct3D 12: DXIL, Metal: MSL source compiled by the driver, entry point `main0`).

## Not supported

- Custom materials (`.efkmat`): `CreateMaterialLoader` returns nullptr
- GPU particles, GPU timer
- Textures other than 2D
