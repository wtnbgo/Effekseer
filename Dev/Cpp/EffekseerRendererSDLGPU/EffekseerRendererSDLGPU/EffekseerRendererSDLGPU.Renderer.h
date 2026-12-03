#ifndef __EFFEKSEERRENDERER_SDLGPU_RENDERER_H__
#define __EFFEKSEERRENDERER_SDLGPU_RENDERER_H__

#include "EffekseerRendererSDLGPU.Base.Pre.h"
#include <EffekseerRendererCommon/EffekseerRenderer.Renderer.h>

/**
	Renderer for SDL3's GPU API (SDL_GPU). Depends only on SDL3 and Effekseer.

	Usage per frame:

		renderer->SetCommandBuffer(commandBuffer);     // the application owns and submits it
		renderer->SetRenderTarget(target);             // color (+ optional depth) to draw into
		renderer->SetProjectionMatrix(...);            // D3D-style clip space (z: 0..1)
		renderer->SetCameraMatrix(...);
		renderer->BeginRendering();
		manager->Draw();
		renderer->EndRendering();                      // records the passes into commandBuffer

	Must be called outside of any SDL_GPU pass. The renderer records the frame and emits it
	in EndRendering (and before a distortion callback) as one copy pass (resource uploads)
	followed by one render pass, because SDL_GPU does not allow copies inside a render pass.
	The color target is loaded and stored (never cleared). The depth target, if given, is
	cleared on the first pass of the frame when RenderTarget::ClearDepth is set.

	Not supported: custom materials (.efkmat; nodes using them are drawn with the standard
	shaders or skipped), GPU particles, GPU timer.
*/

namespace EffekseerRendererSDLGPU
{

struct RenderTarget
{
	//! Color texture (needs SDL_GPU_TEXTUREUSAGE_COLOR_TARGET)
	SDL_GPUTexture* Color = nullptr;
	SDL_GPUTextureFormat ColorFormat = SDL_GPU_TEXTUREFORMAT_INVALID;

	//! Size of Color in pixels (the viewport covers it)
	uint32_t Width = 0;
	uint32_t Height = 0;

	//! Optional depth texture of the same size (needs SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)
	SDL_GPUTexture* Depth = nullptr;
	SDL_GPUTextureFormat DepthFormat = SDL_GPU_TEXTUREFORMAT_INVALID;

	//! Clear Depth on the first pass of the frame
	bool ClearDepth = false;
	float ClearDepthValue = 1.0f;
};

class Renderer;
using RendererRef = ::Effekseer::RefPtr<Renderer>;

::Effekseer::Backend::GraphicsDeviceRef CreateGraphicsDevice(SDL_GPUDevice* device);

/**
	@brief	Wrap a texture owned by the application, e.g. for Renderer::SetBackground (distortion)
			or SetDepth (soft particles). The texture is not released by Effekseer.
*/
::Effekseer::Backend::TextureRef CreateTexture(::Effekseer::Backend::GraphicsDeviceRef graphicsDevice,
											   SDL_GPUTexture* texture,
											   SDL_GPUTextureFormat format,
											   int32_t width,
											   int32_t height);

/**
	@brief	Upload resources (textures, models) created since the last frame now, instead of at the
			next EndRendering. Must be called outside of any pass.
*/
void FlushUploads(::Effekseer::Backend::GraphicsDeviceRef graphicsDevice, SDL_GPUCommandBuffer* commandBuffer);

class Renderer : public ::EffekseerRenderer::Renderer
{
protected:
	Renderer() = default;
	~Renderer() override = default;

public:
	/**
		@param	squareMaxCount				maximum number of sprites in one batch
		@param	isPremultipliedAlphaEnabled	the color target holds premultiplied alpha
		@param	isReversedDepth				depth test with GREATER_OR_EQUAL (reversed-Z)
	*/
	static RendererRef Create(::Effekseer::Backend::GraphicsDeviceRef graphicsDevice,
							  int32_t squareMaxCount,
							  bool isPremultipliedAlphaEnabled = false,
							  bool isReversedDepth = false);

	static RendererRef Create(SDL_GPUDevice* device,
							  int32_t squareMaxCount,
							  bool isPremultipliedAlphaEnabled = false,
							  bool isReversedDepth = false);

	//! Command buffer to record into. Set before BeginRendering; the renderer never submits it.
	virtual void SetCommandBuffer(SDL_GPUCommandBuffer* commandBuffer) = 0;

	//! Target of the following BeginRendering / EndRendering
	virtual void SetRenderTarget(const RenderTarget& target) = 0;
};

} // namespace EffekseerRendererSDLGPU

#endif // __EFFEKSEERRENDERER_SDLGPU_RENDERER_H__
