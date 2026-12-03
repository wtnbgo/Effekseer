#include "EffekseerRendererSDLGPU.Renderer.h"
#include "EffekseerRendererSDLGPU.ModelRenderer.h"
#include "EffekseerRendererSDLGPU.RendererImplemented.h"

#include <EffekseerRendererCommon/EffekseerRenderer.RibbonRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.RingRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.SpriteRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.TrackRendererBase.h>
#include <EffekseerRendererCommon/ModelLoader.h>
#include <EffekseerRendererCommon/TextureLoader.h>

#include <algorithm>
#include <cstring>
#include <memory>

#include "ShaderHeader/ad_model_distortion_ps.h"
#include "ShaderHeader/ad_model_distortion_vs.h"
#include "ShaderHeader/ad_model_lit_ps.h"
#include "ShaderHeader/ad_model_lit_vs.h"
#include "ShaderHeader/ad_model_unlit_ps.h"
#include "ShaderHeader/ad_model_unlit_vs.h"
#include "ShaderHeader/ad_sprite_distortion_vs.h"
#include "ShaderHeader/ad_sprite_lit_vs.h"
#include "ShaderHeader/ad_sprite_unlit_vs.h"
#include "ShaderHeader/model_distortion_ps.h"
#include "ShaderHeader/model_distortion_vs.h"
#include "ShaderHeader/model_lit_ps.h"
#include "ShaderHeader/model_lit_vs.h"
#include "ShaderHeader/model_unlit_ps.h"
#include "ShaderHeader/model_unlit_vs.h"
#include "ShaderHeader/sprite_distortion_vs.h"
#include "ShaderHeader/sprite_lit_vs.h"
#include "ShaderHeader/sprite_unlit_vs.h"

namespace EffekseerRendererSDLGPU
{

#define EFK_SDLGPU_SHADER(name) \
	Backend::ShaderStageCode{g_##name##_spirv,                       \
							 sizeof(g_##name##_spirv),               \
							 g_##name##_dxil,                        \
							 sizeof(g_##name##_dxil),                \
							 g_##name##_msl,                         \
							 sizeof(g_##name##_msl),                 \
							 g_##name##_num_samplers,                \
							 g_##name##_num_uniform_buffers}

const FixedShader& GetFixedShader()
{
	static const FixedShader shaders = {
		EFK_SDLGPU_SHADER(sprite_unlit_vs),
		EFK_SDLGPU_SHADER(sprite_lit_vs),
		EFK_SDLGPU_SHADER(sprite_distortion_vs),
		EFK_SDLGPU_SHADER(model_unlit_vs),
		EFK_SDLGPU_SHADER(model_unlit_ps),
		EFK_SDLGPU_SHADER(model_lit_vs),
		EFK_SDLGPU_SHADER(model_lit_ps),
		EFK_SDLGPU_SHADER(model_distortion_vs),
		EFK_SDLGPU_SHADER(model_distortion_ps),
		EFK_SDLGPU_SHADER(ad_sprite_unlit_vs),
		EFK_SDLGPU_SHADER(ad_sprite_lit_vs),
		EFK_SDLGPU_SHADER(ad_sprite_distortion_vs),
		EFK_SDLGPU_SHADER(ad_model_unlit_vs),
		EFK_SDLGPU_SHADER(ad_model_unlit_ps),
		EFK_SDLGPU_SHADER(ad_model_lit_vs),
		EFK_SDLGPU_SHADER(ad_model_lit_ps),
		EFK_SDLGPU_SHADER(ad_model_distortion_vs),
		EFK_SDLGPU_SHADER(ad_model_distortion_ps),
	};
	return shaders;
}

#undef EFK_SDLGPU_SHADER

::Effekseer::Backend::GraphicsDeviceRef CreateGraphicsDevice(SDL_GPUDevice* device)
{
	if (device == nullptr)
	{
		return nullptr;
	}
	return Effekseer::MakeRefPtr<Backend::GraphicsDevice>(device);
}

::Effekseer::Backend::TextureRef CreateTexture(::Effekseer::Backend::GraphicsDeviceRef graphicsDevice,
											   SDL_GPUTexture* texture,
											   SDL_GPUTextureFormat format,
											   int32_t width,
											   int32_t height)
{
	auto gd = graphicsDevice.DownCast<Backend::GraphicsDevice>();
	if (gd == nullptr)
	{
		return nullptr;
	}
	return gd->CreateTexture(texture, format, width, height);
}

void FlushUploads(::Effekseer::Backend::GraphicsDeviceRef graphicsDevice, SDL_GPUCommandBuffer* commandBuffer)
{
	auto gd = graphicsDevice.DownCast<Backend::GraphicsDevice>();
	if (gd != nullptr)
	{
		gd->FlushUploads(commandBuffer);
	}
}

RendererRef Renderer::Create(::Effekseer::Backend::GraphicsDeviceRef graphicsDevice,
							 int32_t squareMaxCount,
							 bool isPremultipliedAlphaEnabled,
							 bool isReversedDepth)
{
	auto gd = graphicsDevice.DownCast<Backend::GraphicsDevice>();
	if (gd == nullptr)
	{
		return nullptr;
	}

	auto renderer = ::Effekseer::MakeRefPtr<RendererImplemented>(squareMaxCount);
	if (renderer->Initialize(gd, isPremultipliedAlphaEnabled, isReversedDepth))
	{
		return renderer;
	}
	return nullptr;
}

RendererRef Renderer::Create(SDL_GPUDevice* device,
							 int32_t squareMaxCount,
							 bool isPremultipliedAlphaEnabled,
							 bool isReversedDepth)
{
	return Create(CreateGraphicsDevice(device), squareMaxCount, isPremultipliedAlphaEnabled, isReversedDepth);
}

//-----------------------------------------------------------------------------------
// distortion: the application's callback copies the target, so the draws recorded so far
// have to be on the command buffer first
//-----------------------------------------------------------------------------------
class RendererImplemented::InternalDistortingCallback : public EffekseerRenderer::DistortingCallback
{
	RendererImplemented* renderer_;

public:
	InternalDistortingCallback(RendererImplemented* renderer)
		: renderer_(renderer)
	{
	}

	bool OnDistorting(EffekseerRenderer::Renderer* renderer) override
	{
		if (renderer_->distortingCallback_ == nullptr)
		{
			return true;
		}
		renderer_->FlushDraws();
		return renderer_->distortingCallback_->OnDistorting(renderer);
	}
};

//-----------------------------------------------------------------------------------
// RendererImplemented
//-----------------------------------------------------------------------------------

bool RendererImplemented::PipelineKey::operator<(const PipelineKey& v) const
{
	if (ShaderPtr != v.ShaderPtr)
		return ShaderPtr < v.ShaderPtr;
	if (Stride != v.Stride)
		return Stride < v.Stride;
	if (AlphaBlend != v.AlphaBlend)
		return AlphaBlend < v.AlphaBlend;
	if (Culling != v.Culling)
		return Culling < v.Culling;
	if (DepthTest != v.DepthTest)
		return DepthTest < v.DepthTest;
	if (DepthWrite != v.DepthWrite)
		return DepthWrite < v.DepthWrite;
	if (Lines != v.Lines)
		return Lines < v.Lines;
	if (ColorFormat != v.ColorFormat)
		return ColorFormat < v.ColorFormat;
	return DepthFormat < v.DepthFormat;
}

RendererImplemented::RendererImplemented(int32_t squareMaxCount)
	: squareMaxCount_(squareMaxCount)
	, isReversedDepth_(false)
{
	internalDistortingCallback_ = new InternalDistortingCallback(this);
}

RendererImplemented::~RendererImplemented()
{
	drawCommands_.clear();
	keptTextures_.clear();
	keptVertexBuffers_.clear();
	keptIndexBuffers_.clear();
	currentTextures_.fill(nullptr);
	currentVertexBuffer_.Reset();
	currentIndexBuffer_.Reset();

	GetImpl()->DeleteProxyTextures(this);

	ES_SAFE_DELETE(distortingCallback_);
	ES_SAFE_DELETE(internalDistortingCallback_);
	ES_SAFE_DELETE(standardRenderer_);
	ES_SAFE_DELETE(renderState_);

	ReleasePipelines();
	if (graphicsDevice_ != nullptr)
	{
		for (auto& s : samplers_)
		{
			if (s != nullptr)
			{
				SDL_ReleaseGPUSampler(GetDevice(), s);
				s = nullptr;
			}
		}
	}
}

void RendererImplemented::ReleasePipelines()
{
	if (graphicsDevice_ == nullptr)
	{
		return;
	}
	for (auto& p : pipelines_)
	{
		SDL_ReleaseGPUGraphicsPipeline(GetDevice(), p.second);
	}
	pipelines_.clear();
}

bool RendererImplemented::Initialize(Backend::GraphicsDeviceRef graphicsDevice, bool isPremultipliedAlphaEnabled, bool isReversedDepth)
{
	graphicsDevice_ = graphicsDevice;
	isReversedDepth_ = isReversedDepth;
	GetImpl()->IsPremultipliedAlphaEnabled = isPremultipliedAlphaEnabled;

	// The vertex ring grows instead of wrapping within a frame: draws are recorded and emitted later,
	// so every page written in the frame must stay intact until the frame's last flush.
	GetImpl()->InternalVertexBuffer = std::make_shared<EffekseerRenderer::VertexBufferRing>(
		graphicsDevice_,
		EffekseerRenderer::GetMaximumVertexSizeInAllTypes() * squareMaxCount_ * 4,
		1,
		EffekseerRenderer::VertexBufferRingMode::ExpandableForCommandList);
	if (!GetImpl()->InternalVertexBuffer->GetIsValid())
	{
		GetImpl()->InternalVertexBuffer = nullptr;
		return false;
	}

	if (!EffekseerRenderer::GenerateIndexDataStride<int16_t>(graphicsDevice_, squareMaxCount_, indexBuffer_, indexBufferForWireframe_))
	{
		return false;
	}

	renderState_ = new RenderState();

	const auto& fs = GetFixedShader();
	struct ShaderSpec
	{
		std::unique_ptr<EffekseerRenderer::ShaderBase>* Slot;
		const Backend::ShaderStageCode* VS;
		const Backend::ShaderStageCode* PS;
		EffekseerRenderer::RendererShaderType Type;
		int32_t PixelConstantSize;
	};

	const ShaderSpec specs[] = {
		{&GetImpl()->ShaderUnlit, &fs.SpriteUnlit_VS, &fs.ModelUnlit_PS, EffekseerRenderer::RendererShaderType::Unlit, sizeof(EffekseerRenderer::PixelConstantBuffer)},
		{&GetImpl()->ShaderLit, &fs.SpriteLit_VS, &fs.ModelLit_PS, EffekseerRenderer::RendererShaderType::Lit, sizeof(EffekseerRenderer::PixelConstantBuffer)},
		{&GetImpl()->ShaderDistortion, &fs.SpriteDistortion_VS, &fs.ModelDistortion_PS, EffekseerRenderer::RendererShaderType::BackDistortion, sizeof(EffekseerRenderer::PixelConstantBufferDistortion)},
		{&GetImpl()->ShaderAdUnlit, &fs.AdvancedSpriteUnlit_VS, &fs.AdvancedModelUnlit_PS, EffekseerRenderer::RendererShaderType::AdvancedUnlit, sizeof(EffekseerRenderer::PixelConstantBuffer)},
		{&GetImpl()->ShaderAdLit, &fs.AdvancedSpriteLit_VS, &fs.AdvancedModelLit_PS, EffekseerRenderer::RendererShaderType::AdvancedLit, sizeof(EffekseerRenderer::PixelConstantBuffer)},
		{&GetImpl()->ShaderAdDistortion, &fs.AdvancedSpriteDistortion_VS, &fs.AdvancedModelDistortion_PS, EffekseerRenderer::RendererShaderType::AdvancedBackDistortion, sizeof(EffekseerRenderer::PixelConstantBufferDistortion)},
	};

	for (const auto& spec : specs)
	{
		auto backendShader = graphicsDevice_->CreateShader(*spec.VS, *spec.PS);
		auto layout = EffekseerRenderer::GetVertexLayout(graphicsDevice_, spec.Type);
		if (backendShader == nullptr || layout == nullptr)
		{
			return false;
		}
		auto shader = Shader::Create(backendShader, layout);
		shader->SetVertexConstantBufferSize(sizeof(EffekseerRenderer::StandardRendererVertexBuffer));
		shader->SetPixelConstantBufferSize(spec.PixelConstantSize);
		spec.Slot->reset(shader);
	}

	standardRenderer_ = new EffekseerRenderer::StandardRenderer<RendererImplemented, Shader>(this);

	GetImpl()->CreateProxyTextures(this);
	GetImpl()->isSoftParticleEnabled = true;
	GetImpl()->isDepthReversed = isReversedDepth;

	return true;
}

void RendererImplemented::SetCommandBuffer(SDL_GPUCommandBuffer* commandBuffer)
{
	commandBuffer_ = commandBuffer;
}

void RendererImplemented::SetRenderTarget(const RenderTarget& target)
{
	renderTarget_ = target;
}

bool RendererImplemented::BeginRendering()
{
	isFirstPassInFrame_ = true;
	GetImpl()->InternalVertexBuffer->BeginWriteForCommandList();

	impl->CalculateCameraProjectionMatrix();

	renderState_->GetActiveState().Reset();
	renderState_->Update(true);

	standardRenderer_->ResetAndRenderingIfRequired();
	return true;
}

bool RendererImplemented::EndRendering()
{
	standardRenderer_->ResetAndRenderingIfRequired();
	FlushDraws();
	currentIndexBuffer_.Reset();
	currentVertexBuffer_.Reset();
	currentTextures_.fill(nullptr);
	return true;
}

Effekseer::Backend::IndexBufferRef RendererImplemented::GetIndexBuffer()
{
	if (GetRenderMode() == ::Effekseer::RenderMode::Wireframe)
	{
		return indexBufferForWireframe_;
	}
	return indexBuffer_;
}

::Effekseer::SpriteRendererRef RendererImplemented::CreateSpriteRenderer()
{
	return ::Effekseer::SpriteRendererRef(new ::EffekseerRenderer::SpriteRendererBase<RendererImplemented, false>(this));
}

::Effekseer::RibbonRendererRef RendererImplemented::CreateRibbonRenderer()
{
	return ::Effekseer::RibbonRendererRef(new ::EffekseerRenderer::RibbonRendererBase<RendererImplemented, false>(this));
}

::Effekseer::RingRendererRef RendererImplemented::CreateRingRenderer()
{
	return ::Effekseer::RingRendererRef(new ::EffekseerRenderer::RingRendererBase<RendererImplemented, false>(this));
}

::Effekseer::ModelRendererRef RendererImplemented::CreateModelRenderer()
{
	return ModelRenderer::Create(this, &GetFixedShader());
}

::Effekseer::TrackRendererRef RendererImplemented::CreateTrackRenderer()
{
	return ::Effekseer::TrackRendererRef(new ::EffekseerRenderer::TrackRendererBase<RendererImplemented, false>(this));
}

::Effekseer::TextureLoaderRef RendererImplemented::CreateTextureLoader(::Effekseer::FileInterfaceRef fileInterface)
{
	return ::EffekseerRenderer::CreateTextureLoader(graphicsDevice_, fileInterface, ::Effekseer::ColorSpaceType::Gamma);
}

::Effekseer::ModelLoaderRef RendererImplemented::CreateModelLoader(::Effekseer::FileInterfaceRef fileInterface)
{
	return ::Effekseer::MakeRefPtr<EffekseerRenderer::ModelLoader>(graphicsDevice_, fileInterface);
}

::Effekseer::MaterialLoaderRef RendererImplemented::CreateMaterialLoader(::Effekseer::FileInterfaceRef fileInterface)
{
	// Custom materials need a runtime shader compiler for SDL_GPU's formats; not supported yet.
	// Without a loader, nodes with custom materials are not drawn.
	return nullptr;
}

void RendererImplemented::ResetRenderState()
{
	renderState_->GetActiveState().Reset();
	renderState_->Update(true);
}

EffekseerRenderer::DistortingCallback* RendererImplemented::GetDistortingCallback()
{
	return distortingCallback_ != nullptr ? internalDistortingCallback_ : nullptr;
}

void RendererImplemented::SetDistortingCallback(EffekseerRenderer::DistortingCallback* callback)
{
	ES_SAFE_DELETE(distortingCallback_);
	distortingCallback_ = callback;
}

void RendererImplemented::SetVertexBuffer(const Effekseer::Backend::VertexBufferRef& vertexBuffer, int32_t stride)
{
	currentVertexBuffer_ = vertexBuffer;
	currentStride_ = stride;
}

void RendererImplemented::SetIndexBuffer(const Effekseer::Backend::IndexBufferRef& indexBuffer)
{
	currentIndexBuffer_ = indexBuffer;
}

void RendererImplemented::BeginShader(Shader* shader)
{
	currentShader_ = shader;
}

void RendererImplemented::EndShader(Shader* shader)
{
	currentShader_ = nullptr;
}

void RendererImplemented::SetVertexBufferToShader(const void* data, int32_t size, int32_t dstOffset)
{
	assert(currentShader_ != nullptr);
	assert(currentShader_->GetVertexConstantBufferSize() >= size + dstOffset);
	memcpy(static_cast<uint8_t*>(currentShader_->GetVertexConstantBuffer()) + dstOffset, data, size);
}

void RendererImplemented::SetPixelBufferToShader(const void* data, int32_t size, int32_t dstOffset)
{
	assert(currentShader_ != nullptr);
	assert(currentShader_->GetPixelConstantBufferSize() >= size + dstOffset);
	memcpy(static_cast<uint8_t*>(currentShader_->GetPixelConstantBuffer()) + dstOffset, data, size);
}

void RendererImplemented::SetTextures(Shader* shader, Effekseer::Backend::TextureRef* textures, int32_t count)
{
	currentTextureCount_ = std::min(count, static_cast<int32_t>(currentTextures_.size()));
	for (int32_t i = 0; i < currentTextureCount_; i++)
	{
		currentTextures_[i] = textures[i];
	}
}

void RendererImplemented::DrawSprites(int32_t spriteCount, int32_t vertexOffset)
{
	impl->drawcallCount++;
	impl->drawvertexCount += spriteCount * 4;

	const bool lines = GetRenderMode() != ::Effekseer::RenderMode::Normal;
	RecordDraw(static_cast<uint32_t>(spriteCount * (lines ? 8 : 6)), 1, vertexOffset, lines);
}

void RendererImplemented::DrawPolygon(int32_t vertexCount, int32_t indexCount)
{
	DrawPolygonInstanced(vertexCount, indexCount, 1);
}

void RendererImplemented::DrawPolygonInstanced(int32_t vertexCount, int32_t indexCount, int32_t instanceCount)
{
	impl->drawcallCount++;
	impl->drawvertexCount += vertexCount * instanceCount;

	const bool lines = GetRenderMode() != ::Effekseer::RenderMode::Normal;
	RecordDraw(static_cast<uint32_t>(indexCount), static_cast<uint32_t>(instanceCount), 0, lines);
}

SDL_GPUSampler* RendererImplemented::GetSampler(::Effekseer::TextureFilterType filter, ::Effekseer::TextureWrapType wrap)
{
	const int32_t f = filter == ::Effekseer::TextureFilterType::Linear ? 1 : 0;
	const int32_t w = static_cast<int32_t>(wrap);
	const int32_t index = f * 3 + (w >= 0 && w < 3 ? w : 0);
	if (samplers_[index] != nullptr)
	{
		return samplers_[index];
	}

	SDL_GPUSamplerAddressMode mode = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
	if (wrap == ::Effekseer::TextureWrapType::Clamp)
	{
		mode = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
	}
	else if (wrap == ::Effekseer::TextureWrapType::Mirror)
	{
		mode = SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT;
	}

	// same as the DX11 renderer: point or bilinear, mipmaps without blending between levels
	SDL_GPUSamplerCreateInfo info = {};
	info.min_filter = f ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
	info.mag_filter = info.min_filter;
	info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
	info.address_mode_u = mode;
	info.address_mode_v = mode;
	info.address_mode_w = mode;
	info.min_lod = 0.0f;
	info.max_lod = 1000.0f;
	samplers_[index] = SDL_CreateGPUSampler(GetDevice(), &info);
	return samplers_[index];
}

SDL_GPUGraphicsPipeline* RendererImplemented::GetOrCreatePipeline(bool lines)
{
	const auto& state = renderState_->GetActiveState();
	const bool hasDepth = renderTarget_.Depth != nullptr && renderTarget_.DepthFormat != SDL_GPU_TEXTUREFORMAT_INVALID;
	const auto& shader = currentShader_->GetShader();

	PipelineKey key;
	key.ShaderPtr = shader.Get();
	key.Stride = currentStride_;
	key.AlphaBlend = state.AlphaBlend;
	key.Culling = state.CullingType;
	key.DepthTest = hasDepth && state.DepthTest;
	key.DepthWrite = hasDepth && state.DepthWrite;
	key.Lines = lines;
	key.ColorFormat = renderTarget_.ColorFormat;
	key.DepthFormat = hasDepth ? renderTarget_.DepthFormat : SDL_GPU_TEXTUREFORMAT_INVALID;

	auto it = pipelines_.find(key);
	if (it != pipelines_.end())
	{
		return it->second;
	}

	// vertex input
	const auto& elements = currentShader_->GetVertexLayout()->GetElements();
	std::vector<SDL_GPUVertexAttribute> attributes(elements.size());
	for (size_t i = 0; i < elements.size(); i++)
	{
		attributes[i].location = static_cast<Uint32>(i);
		attributes[i].buffer_slot = 0;
		attributes[i].format = elements[i].Format;
		attributes[i].offset = elements[i].Offset;
	}
	SDL_GPUVertexBufferDescription vbDesc = {};
	vbDesc.slot = 0;
	vbDesc.pitch = static_cast<Uint32>(currentStride_);
	vbDesc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

	// blending (same table as the other backends)
	SDL_GPUColorTargetBlendState blend = {};
	blend.enable_blend = true;
	blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
	blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
	blend.alpha_blend_op = SDL_GPU_BLENDOP_MAX;
	blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
	const bool premultiplied = GetImpl()->IsPremultipliedAlphaEnabled;

	switch (state.AlphaBlend)
	{
	case ::Effekseer::AlphaBlendType::Opacity:
		blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
		blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
		break;
	case ::Effekseer::AlphaBlendType::Blend:
		blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
		blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
		if (premultiplied)
		{
			blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
			blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
			blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
		}
		break;
	case ::Effekseer::AlphaBlendType::Add:
		blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
		blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
		if (premultiplied)
		{
			blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
			blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
			blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
		}
		break;
	case ::Effekseer::AlphaBlendType::Sub:
		blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
		blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
		blend.color_blend_op = SDL_GPU_BLENDOP_REVERSE_SUBTRACT;
		blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
		blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
		blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
		break;
	case ::Effekseer::AlphaBlendType::Mul:
		blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
		blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_COLOR;
		blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
		blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
		blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
		break;
	default:
		break;
	}

	SDL_GPUColorTargetDescription colorDesc = {};
	colorDesc.format = renderTarget_.ColorFormat;
	colorDesc.blend_state = blend;

	SDL_GPUGraphicsPipelineCreateInfo info = {};
	info.vertex_shader = shader->GetVertexShader();
	info.fragment_shader = shader->GetPixelShader();
	info.vertex_input_state.vertex_buffer_descriptions = &vbDesc;
	info.vertex_input_state.num_vertex_buffers = 1;
	info.vertex_input_state.vertex_attributes = attributes.data();
	info.vertex_input_state.num_vertex_attributes = static_cast<Uint32>(attributes.size());
	info.primitive_type = lines ? SDL_GPU_PRIMITIVETYPE_LINELIST : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;

	// same as the DX11 renderer: clockwise is the front face (counterclockwise with reversed depth)
	info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
	info.rasterizer_state.front_face = isReversedDepth_ ? SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE : SDL_GPU_FRONTFACE_CLOCKWISE;
	switch (state.CullingType)
	{
	case ::Effekseer::CullingType::Front:
		info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
		break;
	case ::Effekseer::CullingType::Back:
		info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_FRONT;
		break;
	default:
		info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
		break;
	}
	info.rasterizer_state.enable_depth_clip = true;

	info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;

	if (hasDepth)
	{
		info.depth_stencil_state.enable_depth_test = key.DepthTest;
		info.depth_stencil_state.enable_depth_write = key.DepthWrite;
		info.depth_stencil_state.compare_op = isReversedDepth_ ? SDL_GPU_COMPAREOP_GREATER_OR_EQUAL : SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
	}

	info.target_info.color_target_descriptions = &colorDesc;
	info.target_info.num_color_targets = 1;
	info.target_info.has_depth_stencil_target = hasDepth;
	info.target_info.depth_stencil_format = key.DepthFormat;

	auto pipeline = SDL_CreateGPUGraphicsPipeline(GetDevice(), &info);
	pipelines_[key] = pipeline;
	return pipeline;
}

void RendererImplemented::RecordDraw(uint32_t indexCount, uint32_t instanceCount, int32_t baseVertex, bool lines)
{
	if (currentShader_ == nullptr || currentVertexBuffer_ == nullptr || currentIndexBuffer_ == nullptr || indexCount == 0 || instanceCount == 0)
	{
		return;
	}
	if (renderTarget_.Color == nullptr || renderTarget_.ColorFormat == SDL_GPU_TEXTUREFORMAT_INVALID)
	{
		return;
	}

	auto pipeline = GetOrCreatePipeline(lines);
	if (pipeline == nullptr)
	{
		return;
	}

	auto vb = currentVertexBuffer_.DownCast<Backend::VertexBuffer>();
	auto ib = currentIndexBuffer_.DownCast<Backend::IndexBuffer>();

	DrawCommand cmd = {};
	cmd.Pipeline = pipeline;
	cmd.VertexBuffer = vb->GetBuffer();
	cmd.IndexBuffer = ib->GetBuffer();
	cmd.IndexElementSize = ib->GetElementSize();
	cmd.IndexCount = indexCount;
	cmd.InstanceCount = instanceCount;
	cmd.BaseVertex = baseVertex;

	// textures: every sampler the shader declares must be bound
	const auto& state = renderState_->GetActiveState();
	const uint32_t samplerCount = std::min<uint32_t>(currentShader_->GetShader()->GetPixelSamplerCount(), static_cast<uint32_t>(cmd.Textures.size()));
	auto white = GetImpl()->GetProxyTexture(EffekseerRenderer::ProxyTextureType::White);
	for (uint32_t i = 0; i < samplerCount; i++)
	{
		Effekseer::Backend::TextureRef texture = (static_cast<int32_t>(i) < currentTextureCount_) ? currentTextures_[i] : nullptr;
		if (texture == nullptr)
		{
			texture = white;
		}
		auto t = texture.DownCast<Backend::Texture>();
		cmd.Textures[i].texture = t->GetTexture();
		cmd.Textures[i].sampler = GetSampler(state.TextureFilterTypes[i], state.TextureWrapTypes[i]);
		keptTextures_.push_back(texture);
	}
	cmd.TextureCount = samplerCount;

	// uniform data (16-byte aligned copies)
	auto pushUniform = [this](const void* data, int32_t size, uint32_t& offset, uint32_t& outSize)
	{
		offset = static_cast<uint32_t>((uniformData_.size() + 15) & ~static_cast<size_t>(15));
		outSize = static_cast<uint32_t>(size);
		uniformData_.resize(offset + size);
		if (size > 0)
		{
			memcpy(uniformData_.data() + offset, data, size);
		}
	};
	pushUniform(currentShader_->GetVertexConstantBuffer(), currentShader_->GetVertexConstantBufferSize(), cmd.VertexUniformOffset, cmd.VertexUniformSize);
	pushUniform(currentShader_->GetPixelConstantBuffer(), currentShader_->GetPixelConstantBufferSize(), cmd.PixelUniformOffset, cmd.PixelUniformSize);

	// buffers must outlive the commands (SDL releases a buffer at once unless a submitted command uses it)
	keptVertexBuffers_.push_back(currentVertexBuffer_);
	keptIndexBuffers_.push_back(currentIndexBuffer_);

	drawCommands_.push_back(cmd);
}

void RendererImplemented::FlushDraws()
{
	auto clear = [this]()
	{
		drawCommands_.clear();
		uniformData_.clear();
		keptTextures_.clear();
		keptVertexBuffers_.clear();
		keptIndexBuffers_.clear();
	};

	if (commandBuffer_ == nullptr)
	{
		clear();
		return;
	}

	graphicsDevice_->FlushUploads(commandBuffer_);

	if (drawCommands_.empty() || renderTarget_.Color == nullptr)
	{
		clear();
		return;
	}

	SDL_GPUColorTargetInfo color = {};
	color.texture = renderTarget_.Color;
	color.load_op = SDL_GPU_LOADOP_LOAD;
	color.store_op = SDL_GPU_STOREOP_STORE;

	const bool hasDepth = renderTarget_.Depth != nullptr && renderTarget_.DepthFormat != SDL_GPU_TEXTUREFORMAT_INVALID;
	SDL_GPUDepthStencilTargetInfo depth = {};
	if (hasDepth)
	{
		const bool clearDepth = isFirstPassInFrame_ && renderTarget_.ClearDepth;
		depth.texture = renderTarget_.Depth;
		depth.load_op = clearDepth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
		depth.clear_depth = renderTarget_.ClearDepthValue;
		depth.store_op = SDL_GPU_STOREOP_STORE;
		depth.stencil_load_op = clearDepth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
		depth.stencil_store_op = SDL_GPU_STOREOP_STORE;
		depth.clear_stencil = 0;
	}

	SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commandBuffer_, &color, 1, hasDepth ? &depth : nullptr);
	if (pass == nullptr)
	{
		clear();
		return;
	}

	SDL_GPUViewport viewport = {};
	viewport.w = static_cast<float>(renderTarget_.Width);
	viewport.h = static_cast<float>(renderTarget_.Height);
	viewport.min_depth = 0.0f;
	viewport.max_depth = 1.0f;
	SDL_SetGPUViewport(pass, &viewport);

	SDL_GPUGraphicsPipeline* boundPipeline = nullptr;
	for (const auto& cmd : drawCommands_)
	{
		if (cmd.Pipeline != boundPipeline)
		{
			SDL_BindGPUGraphicsPipeline(pass, cmd.Pipeline);
			boundPipeline = cmd.Pipeline;
		}

		SDL_GPUBufferBinding vb = {cmd.VertexBuffer, 0};
		SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
		SDL_GPUBufferBinding ib = {cmd.IndexBuffer, 0};
		SDL_BindGPUIndexBuffer(pass, &ib, cmd.IndexElementSize);
		if (cmd.TextureCount > 0)
		{
			SDL_BindGPUFragmentSamplers(pass, 0, cmd.Textures.data(), cmd.TextureCount);
		}
		if (cmd.VertexUniformSize > 0)
		{
			SDL_PushGPUVertexUniformData(commandBuffer_, 0, uniformData_.data() + cmd.VertexUniformOffset, cmd.VertexUniformSize);
		}
		if (cmd.PixelUniformSize > 0)
		{
			SDL_PushGPUFragmentUniformData(commandBuffer_, 0, uniformData_.data() + cmd.PixelUniformOffset, cmd.PixelUniformSize);
		}
		SDL_DrawGPUIndexedPrimitives(pass, cmd.IndexCount, cmd.InstanceCount, 0, cmd.BaseVertex, 0);
	}

	SDL_EndGPURenderPass(pass);
	isFirstPassInFrame_ = false;
	clear();
}

} // namespace EffekseerRendererSDLGPU
