#ifndef __EFFEKSEERRENDERER_SDLGPU_RENDERER_IMPLEMENTED_H__
#define __EFFEKSEERRENDERER_SDLGPU_RENDERER_IMPLEMENTED_H__

#include "EffekseerRendererSDLGPU.Renderer.h"
#include "EffekseerRendererSDLGPU.Shader.h"
#include "GraphicsDevice.h"
#include <EffekseerRendererCommon/EffekseerRenderer.CommonUtils.h>
#include <EffekseerRendererCommon/EffekseerRenderer.RenderStateBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.StandardRenderer.h>
#include <array>
#include <map>
#include <vector>

namespace EffekseerRendererSDLGPU
{

//! Compiled code of the built-in shaders
struct FixedShader
{
	Backend::ShaderStageCode SpriteUnlit_VS;
	Backend::ShaderStageCode SpriteLit_VS;
	Backend::ShaderStageCode SpriteDistortion_VS;
	Backend::ShaderStageCode ModelUnlit_VS;
	Backend::ShaderStageCode ModelUnlit_PS;
	Backend::ShaderStageCode ModelLit_VS;
	Backend::ShaderStageCode ModelLit_PS;
	Backend::ShaderStageCode ModelDistortion_VS;
	Backend::ShaderStageCode ModelDistortion_PS;
	Backend::ShaderStageCode AdvancedSpriteUnlit_VS;
	Backend::ShaderStageCode AdvancedSpriteLit_VS;
	Backend::ShaderStageCode AdvancedSpriteDistortion_VS;
	Backend::ShaderStageCode AdvancedModelUnlit_VS;
	Backend::ShaderStageCode AdvancedModelUnlit_PS;
	Backend::ShaderStageCode AdvancedModelLit_VS;
	Backend::ShaderStageCode AdvancedModelLit_PS;
	Backend::ShaderStageCode AdvancedModelDistortion_VS;
	Backend::ShaderStageCode AdvancedModelDistortion_PS;
};

const FixedShader& GetFixedShader();

//! RenderState: SDL_GPU bakes the state into the pipeline, which is picked per draw
class RenderState : public ::EffekseerRenderer::RenderStateBase
{
public:
	void Update(bool forced) override
	{
		active_ = next_;
	}
};

class RendererImplemented : public Renderer, public ::Effekseer::ReferenceObject
{
	struct PipelineKey
	{
		const Backend::Shader* ShaderPtr;
		int32_t Stride;
		::Effekseer::AlphaBlendType AlphaBlend;
		::Effekseer::CullingType Culling;
		bool DepthTest;
		bool DepthWrite;
		bool Lines;
		SDL_GPUTextureFormat ColorFormat;
		SDL_GPUTextureFormat DepthFormat;

		bool operator<(const PipelineKey& v) const;
	};

	struct DrawCommand
	{
		SDL_GPUGraphicsPipeline* Pipeline;
		SDL_GPUBuffer* VertexBuffer;
		SDL_GPUBuffer* IndexBuffer;
		SDL_GPUIndexElementSize IndexElementSize;
		uint32_t IndexCount;
		uint32_t InstanceCount;
		int32_t BaseVertex;
		uint32_t TextureCount;
		std::array<SDL_GPUTextureSamplerBinding, ::Effekseer::TextureSlotMax> Textures;
		uint32_t VertexUniformOffset;
		uint32_t VertexUniformSize;
		uint32_t PixelUniformOffset;
		uint32_t PixelUniformSize;
	};

	class InternalDistortingCallback;

	Backend::GraphicsDeviceRef graphicsDevice_;
	int32_t squareMaxCount_;
	bool isReversedDepth_;

	Effekseer::Backend::IndexBufferRef indexBuffer_;
	Effekseer::Backend::IndexBufferRef indexBufferForWireframe_;

	EffekseerRenderer::StandardRenderer<RendererImplemented, Shader>* standardRenderer_ = nullptr;
	RenderState* renderState_ = nullptr;
	EffekseerRenderer::DistortingCallback* distortingCallback_ = nullptr;
	InternalDistortingCallback* internalDistortingCallback_ = nullptr;

	SDL_GPUCommandBuffer* commandBuffer_ = nullptr;
	RenderTarget renderTarget_;
	bool isFirstPassInFrame_ = true;

	std::map<PipelineKey, SDL_GPUGraphicsPipeline*> pipelines_;
	std::array<SDL_GPUSampler*, 6> samplers_ = {};

	// state set by the Common templates before each draw
	Shader* currentShader_ = nullptr;
	Effekseer::Backend::VertexBufferRef currentVertexBuffer_;
	int32_t currentStride_ = 0;
	Effekseer::Backend::IndexBufferRef currentIndexBuffer_;
	std::array<Effekseer::Backend::TextureRef, ::Effekseer::TextureSlotMax> currentTextures_;
	int32_t currentTextureCount_ = 0;

	// recorded draws, emitted by FlushDraws
	std::vector<DrawCommand> drawCommands_;
	std::vector<uint8_t> uniformData_;
	std::vector<Effekseer::Backend::TextureRef> keptTextures_;
	std::vector<Effekseer::Backend::VertexBufferRef> keptVertexBuffers_;
	std::vector<Effekseer::Backend::IndexBufferRef> keptIndexBuffers_;

	SDL_GPUDevice* GetDevice() const
	{
		return graphicsDevice_->GetDevice();
	}

	SDL_GPUGraphicsPipeline* GetOrCreatePipeline(bool lines);
	SDL_GPUSampler* GetSampler(::Effekseer::TextureFilterType filter, ::Effekseer::TextureWrapType wrap);
	void RecordDraw(uint32_t indexCount, uint32_t instanceCount, int32_t baseVertex, bool lines);
	void ReleasePipelines();

public:
	RendererImplemented(int32_t squareMaxCount);
	~RendererImplemented() override;

	bool Initialize(Backend::GraphicsDeviceRef graphicsDevice, bool isPremultipliedAlphaEnabled, bool isReversedDepth);

	//! Emit the recorded draws: upload pass, then one render pass into the current target
	void FlushDraws();

	// Renderer
	void SetCommandBuffer(SDL_GPUCommandBuffer* commandBuffer) override;
	void SetRenderTarget(const RenderTarget& target) override;

	// EffekseerRenderer::Renderer
	void OnLostDevice() override
	{
	}
	void OnResetDevice() override
	{
	}
	void SetRestorationOfStatesFlag(bool flag) override
	{
	}
	bool BeginRendering() override;
	bool EndRendering() override;
	int32_t GetSquareMaxCount() const override
	{
		return squareMaxCount_;
	}
	::Effekseer::SpriteRendererRef CreateSpriteRenderer() override;
	::Effekseer::RibbonRendererRef CreateRibbonRenderer() override;
	::Effekseer::RingRendererRef CreateRingRenderer() override;
	::Effekseer::ModelRendererRef CreateModelRenderer() override;
	::Effekseer::TrackRendererRef CreateTrackRenderer() override;
	::Effekseer::TextureLoaderRef CreateTextureLoader(::Effekseer::FileInterfaceRef fileInterface = nullptr) override;
	::Effekseer::ModelLoaderRef CreateModelLoader(::Effekseer::FileInterfaceRef fileInterface = nullptr) override;
	::Effekseer::MaterialLoaderRef CreateMaterialLoader(::Effekseer::FileInterfaceRef fileInterface = nullptr) override;
	void ResetRenderState() override;
	EffekseerRenderer::DistortingCallback* GetDistortingCallback() override;
	void SetDistortingCallback(EffekseerRenderer::DistortingCallback* callback) override;
	Effekseer::Backend::GraphicsDeviceRef GetGraphicsDevice() const override
	{
		return graphicsDevice_;
	}

	// used by the Common templates
	const Backend::GraphicsDeviceRef& GetGraphicsDeviceInternal() const
	{
		return graphicsDevice_;
	}
	Effekseer::Backend::IndexBufferRef GetIndexBuffer();
	::EffekseerRenderer::RenderStateBase* GetRenderState()
	{
		return renderState_;
	}
	EffekseerRenderer::StandardRenderer<RendererImplemented, Shader>* GetStandardRenderer()
	{
		return standardRenderer_;
	}
	void SetVertexBuffer(const Effekseer::Backend::VertexBufferRef& vertexBuffer, int32_t stride);
	void SetIndexBuffer(const Effekseer::Backend::IndexBufferRef& indexBuffer);
	void SetLayout(Shader* shader)
	{
	}
	void DrawSprites(int32_t spriteCount, int32_t vertexOffset);
	void DrawPolygon(int32_t vertexCount, int32_t indexCount);
	void DrawPolygonInstanced(int32_t vertexCount, int32_t indexCount, int32_t instanceCount);
	void BeginShader(Shader* shader);
	void EndShader(Shader* shader);
	void SetVertexBufferToShader(const void* data, int32_t size, int32_t dstOffset);
	void SetPixelBufferToShader(const void* data, int32_t size, int32_t dstOffset);
	void SetTextures(Shader* shader, Effekseer::Backend::TextureRef* textures, int32_t count);

	int GetRef() override
	{
		return ::Effekseer::ReferenceObject::GetRef();
	}
	int AddRef() override
	{
		return ::Effekseer::ReferenceObject::AddRef();
	}
	int Release() override
	{
		return ::Effekseer::ReferenceObject::Release();
	}
};

} // namespace EffekseerRendererSDLGPU

#endif
