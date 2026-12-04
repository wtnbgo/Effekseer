#include "GraphicsDevice.h"
#include <EffekseerRendererCommon/EffekseerRenderer.CommonUtils.h>
#include <algorithm>
#include <cstring>

namespace EffekseerRendererSDLGPU
{
namespace Backend
{

SDL_GPUTextureFormat ConvertTextureFormat(Effekseer::Backend::TextureFormatType format)
{
	using F = Effekseer::Backend::TextureFormatType;
	switch (format)
	{
	case F::R8G8B8A8_UNORM:
		return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
	case F::B8G8R8A8_UNORM:
		return SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
	case F::R8_UNORM:
		return SDL_GPU_TEXTUREFORMAT_R8_UNORM;
	case F::R16_FLOAT:
		return SDL_GPU_TEXTUREFORMAT_R16_FLOAT;
	case F::R32_FLOAT:
		return SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
	case F::R16G16_FLOAT:
		return SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
	case F::R16G16B16A16_FLOAT:
		return SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
	case F::R32G32B32A32_FLOAT:
		return SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT;
	case F::BC1:
		return SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM;
	case F::BC2:
		return SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM;
	case F::BC3:
		return SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM;
	case F::BC7:
		return SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM;
	case F::R8G8B8A8_UNORM_SRGB:
		return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB;
	case F::B8G8R8A8_UNORM_SRGB:
		return SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB;
	case F::BC1_SRGB:
		return SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM_SRGB;
	case F::BC2_SRGB:
		return SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM_SRGB;
	case F::BC3_SRGB:
		return SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM_SRGB;
	case F::BC7_SRGB:
		return SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB;
	case F::D32:
		return SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
	case F::D24S8:
		return SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
	case F::D32S8:
		return SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
	default:
		return SDL_GPU_TEXTUREFORMAT_INVALID;
	}
}

static bool IsBlockCompressed(Effekseer::Backend::TextureFormatType format)
{
	using F = Effekseer::Backend::TextureFormatType;
	switch (format)
	{
	case F::BC1:
	case F::BC2:
	case F::BC3:
	case F::BC7:
	case F::BC1_SRGB:
	case F::BC2_SRGB:
	case F::BC3_SRGB:
	case F::BC7_SRGB:
		return true;
	default:
		return false;
	}
}

static bool IsDepthFormat(Effekseer::Backend::TextureFormatType format)
{
	using F = Effekseer::Backend::TextureFormatType;
	return format == F::D24S8 || format == F::D32 || format == F::D32S8;
}

//-----------------------------------------------------------------------------------
// Buffer
//-----------------------------------------------------------------------------------

Buffer::~Buffer()
{
	if (graphicsDevice_ != nullptr)
	{
		graphicsDevice_->CancelUploads(this);
		if (buffer_ != nullptr)
		{
			SDL_ReleaseGPUBuffer(graphicsDevice_->GetDevice(), buffer_);
		}
		graphicsDevice_->Release();
	}
}

bool Buffer::InitBuffer(GraphicsDevice* graphicsDevice, SDL_GPUBufferUsageFlags usage, int32_t size, bool isDynamic, const void* initialData)
{
	if (size <= 0)
	{
		return false;
	}

	SDL_GPUBufferCreateInfo info = {};
	info.usage = usage;
	info.size = static_cast<Uint32>(size);
	buffer_ = SDL_CreateGPUBuffer(graphicsDevice->GetDevice(), &info);
	if (buffer_ == nullptr)
	{
		return false;
	}

	graphicsDevice_ = graphicsDevice;
	graphicsDevice_->AddRef();
	size_ = size;
	isDynamic_ = isDynamic;

	if (initialData != nullptr)
	{
		UpdateBuffer(initialData, size, 0);
	}
	return true;
}

void Buffer::UpdateBuffer(const void* src, int32_t size, int32_t offset)
{
	if (size <= 0 || offset < 0 || offset + size > size_)
	{
		return;
	}
	// A dynamic buffer is rewritten every frame, and a draw only ever reads the range written for it
	// in the same flush, so it may be cycled (SDL gives a fresh buffer while the GPU still reads the old one).
	graphicsDevice_->QueueBufferUpload(this, buffer_, src, static_cast<uint32_t>(size), static_cast<uint32_t>(offset), isDynamic_);
}

bool VertexBuffer::Init(GraphicsDevice* graphicsDevice, int32_t size, const void* initialData, bool isDynamic)
{
	return InitBuffer(graphicsDevice, SDL_GPU_BUFFERUSAGE_VERTEX, size, isDynamic, initialData);
}

void VertexBuffer::UpdateData(const void* src, int32_t size, int32_t offset)
{
	UpdateBuffer(src, size, offset);
}

bool IndexBuffer::Init(GraphicsDevice* graphicsDevice, int32_t elementCount, const void* initialData, Effekseer::Backend::IndexBufferStrideType stride)
{
	strideType_ = stride;
	elementCount_ = elementCount;
	const int32_t elementSize = stride == Effekseer::Backend::IndexBufferStrideType::Stride4 ? 4 : 2;
	return InitBuffer(graphicsDevice, SDL_GPU_BUFFERUSAGE_INDEX, elementCount * elementSize, false, initialData);
}

void IndexBuffer::UpdateData(const void* src, int32_t size, int32_t offset)
{
	UpdateBuffer(src, size, offset);
}

//-----------------------------------------------------------------------------------
// Texture
//-----------------------------------------------------------------------------------

Texture::~Texture()
{
	if (graphicsDevice_ != nullptr)
	{
		graphicsDevice_->CancelUploads(this);
		if (texture_ != nullptr && !isExternal_)
		{
			SDL_ReleaseGPUTexture(graphicsDevice_->GetDevice(), texture_);
		}
		graphicsDevice_->Release();
	}
}

bool Texture::Init(GraphicsDevice* graphicsDevice, const Effekseer::Backend::TextureParameter& param, const Effekseer::CustomVector<uint8_t>& initialData)
{
	if (param.Dimension != 2)
	{
		// 3D textures and texture arrays are only used by GPU particles, which this backend does not implement
		return false;
	}

	const auto format = ConvertTextureFormat(param.Format);
	if (format == SDL_GPU_TEXTUREFORMAT_INVALID)
	{
		return false;
	}

	const int32_t width = param.Size[0];
	const int32_t height = param.Size[1];
	if (width <= 0 || height <= 0)
	{
		return false;
	}

	// MipLevelCount 0 means "a full chain generated from level 0"
	const bool generateMipmaps = param.MipLevelCount < 1 && !IsBlockCompressed(param.Format) && !IsDepthFormat(param.Format);
	int32_t mipLevels = param.MipLevelCount;
	if (mipLevels < 1)
	{
		mipLevels = 1;
		if (generateMipmaps)
		{
			int32_t s = std::max(width, height);
			while (s > 1)
			{
				s >>= 1;
				mipLevels++;
			}
		}
	}

	SDL_GPUTextureCreateInfo info = {};
	info.type = SDL_GPU_TEXTURETYPE_2D;
	info.format = format;
	info.width = static_cast<Uint32>(width);
	info.height = static_cast<Uint32>(height);
	info.layer_count_or_depth = 1;
	info.num_levels = static_cast<Uint32>(mipLevels);
	info.sample_count = SDL_GPU_SAMPLECOUNT_1;
	if (IsDepthFormat(param.Format))
	{
		info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
	}
	else
	{
		info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
		// SDL_GenerateMipmapsForGPUTexture needs a texture it can render to
		if (generateMipmaps || (param.Usage & Effekseer::Backend::TextureUsageType::RenderTarget) != Effekseer::Backend::TextureUsageType::None)
		{
			info.usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
		}
	}

	texture_ = SDL_CreateGPUTexture(graphicsDevice->GetDevice(), &info);
	if (texture_ == nullptr)
	{
		return false;
	}

	graphicsDevice_ = graphicsDevice;
	graphicsDevice_->AddRef();
	format_ = format;
	param_ = param;
	param_.MipLevelCount = mipLevels;

	if (!initialData.empty())
	{
		// initialData holds level 0 (and, for DDS, the following levels) tightly packed
		size_t offset = 0;
		const int32_t providedLevels = generateMipmaps ? 1 : mipLevels;
		for (int32_t level = 0; level < providedLevels; level++)
		{
			const int32_t w = std::max(1, width >> level);
			const int32_t h = std::max(1, height >> level);
			int32_t pitch = 0;
			int32_t rows = 0;
			EffekseerRenderer::CalculateAlignedTextureInformation(param.Format, {w, h}, pitch, rows);
			const size_t levelSize = static_cast<size_t>(pitch) * static_cast<size_t>(rows);
			if (offset + levelSize > initialData.size())
			{
				break;
			}
			graphicsDevice_->QueueTextureUpload(this, texture_, static_cast<uint32_t>(level), static_cast<uint32_t>(w), static_cast<uint32_t>(h), initialData.data() + offset, static_cast<uint32_t>(levelSize));
			offset += levelSize;
		}

		if (generateMipmaps && mipLevels > 1)
		{
			graphicsDevice_->QueueMipmapGeneration(this);
		}
	}

	return true;
}

bool Texture::Init(GraphicsDevice* graphicsDevice, SDL_GPUTexture* texture, SDL_GPUTextureFormat format, int32_t width, int32_t height)
{
	if (texture == nullptr)
	{
		return false;
	}
	graphicsDevice_ = graphicsDevice;
	graphicsDevice_->AddRef();
	texture_ = texture;
	format_ = format;
	isExternal_ = true;
	param_.Size = {width, height, 1};
	param_.Dimension = 2;
	param_.MipLevelCount = 1;
	param_.Usage = Effekseer::Backend::TextureUsageType::External;
	return true;
}

//-----------------------------------------------------------------------------------
// VertexLayout
//-----------------------------------------------------------------------------------

bool VertexLayout::Init(const Effekseer::Backend::VertexLayoutElement* elements, int32_t elementCount)
{
	uint32_t offset = 0;
	elements_.clear();
	for (int32_t i = 0; i < elementCount; i++)
	{
		VertexLayoutElementInfo e;
		e.Offset = offset;
		switch (elements[i].Format)
		{
		case Effekseer::Backend::VertexLayoutFormat::R32_FLOAT:
			e.Format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
			offset += 4;
			break;
		case Effekseer::Backend::VertexLayoutFormat::R32G32_FLOAT:
			e.Format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
			offset += 8;
			break;
		case Effekseer::Backend::VertexLayoutFormat::R32G32B32_FLOAT:
			e.Format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
			offset += 12;
			break;
		case Effekseer::Backend::VertexLayoutFormat::R32G32B32A32_FLOAT:
			e.Format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
			offset += 16;
			break;
		case Effekseer::Backend::VertexLayoutFormat::R8G8B8A8_UNORM:
			e.Format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
			offset += 4;
			break;
		case Effekseer::Backend::VertexLayoutFormat::R8G8B8A8_UINT:
			e.Format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4;
			offset += 4;
			break;
		default:
			return false;
		}
		elements_.push_back(e);
	}
	return true;
}

//-----------------------------------------------------------------------------------
// Shader
//-----------------------------------------------------------------------------------

Shader::~Shader()
{
	if (graphicsDevice_ != nullptr)
	{
		if (vertexShader_ != nullptr)
		{
			SDL_ReleaseGPUShader(graphicsDevice_->GetDevice(), vertexShader_);
		}
		if (pixelShader_ != nullptr)
		{
			SDL_ReleaseGPUShader(graphicsDevice_->GetDevice(), pixelShader_);
		}
		graphicsDevice_->Release();
	}
}

static SDL_GPUShader* CreateStage(SDL_GPUDevice* device, const ShaderStageCode& code, SDL_GPUShaderStage stage)
{
	const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);

	SDL_GPUShaderCreateInfo info = {};
	info.stage = stage;
	info.entrypoint = "main";
	info.num_samplers = code.NumSamplers;
	info.num_uniform_buffers = code.NumUniformBuffers;

	if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) && code.SPIRV != nullptr)
	{
		info.format = SDL_GPU_SHADERFORMAT_SPIRV;
		info.code = code.SPIRV;
		info.code_size = code.SPIRVSize;
	}
	else if ((formats & SDL_GPU_SHADERFORMAT_DXIL) && code.DXIL != nullptr)
	{
		info.format = SDL_GPU_SHADERFORMAT_DXIL;
		info.code = code.DXIL;
		info.code_size = code.DXILSize;
	}
	else if ((formats & SDL_GPU_SHADERFORMAT_MSL) && code.MSL != nullptr)
	{
		info.format = SDL_GPU_SHADERFORMAT_MSL;
		info.code = code.MSL;
		info.code_size = code.MSLSize;
		// spirv-cross renames the entry point of MSL to main0
		info.entrypoint = "main0";
	}
	else
	{
		return nullptr;
	}

	return SDL_CreateGPUShader(device, &info);
}

bool Shader::Init(GraphicsDevice* graphicsDevice, const ShaderStageCode& vs, const ShaderStageCode& ps)
{
	vertexShader_ = CreateStage(graphicsDevice->GetDevice(), vs, SDL_GPU_SHADERSTAGE_VERTEX);
	pixelShader_ = CreateStage(graphicsDevice->GetDevice(), ps, SDL_GPU_SHADERSTAGE_FRAGMENT);
	graphicsDevice_ = graphicsDevice;
	graphicsDevice_->AddRef();
	pixelSamplerCount_ = ps.NumSamplers;
	return vertexShader_ != nullptr && pixelShader_ != nullptr;
}

//-----------------------------------------------------------------------------------
// GraphicsDevice
//-----------------------------------------------------------------------------------

GraphicsDevice::GraphicsDevice(SDL_GPUDevice* device)
	: device_(device)
{
}

GraphicsDevice::~GraphicsDevice()
{
	if (transferBuffer_ != nullptr)
	{
		SDL_ReleaseGPUTransferBuffer(device_, transferBuffer_);
	}
}

void GraphicsDevice::QueueBufferUpload(Buffer* target, SDL_GPUBuffer* buffer, const void* data, uint32_t size, uint32_t offset, bool allowCycle)
{
	PendingBufferUpload u;
	u.Target = target;
	u.GpuBuffer = buffer;
	u.Offset = offset;
	u.Size = size;
	u.StagingOffset = static_cast<uint32_t>(staging_.size());
	// Cycle only on the first upload to the buffer in this flush; later ones must land in the same instance
	u.Cycle = allowCycle && cycledBuffers_.insert(target).second;
	staging_.insert(staging_.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
	bufferUploads_.push_back(u);
}

void GraphicsDevice::QueueTextureUpload(Texture* target, SDL_GPUTexture* texture, uint32_t mipLevel, uint32_t width, uint32_t height, const void* data, uint32_t size)
{
	// keep texture uploads 16-byte aligned in the transfer buffer (block-compressed formats)
	staging_.resize((staging_.size() + 15) & ~static_cast<size_t>(15));

	PendingTextureUpload u;
	u.Target = target;
	u.GpuTexture = texture;
	u.MipLevel = mipLevel;
	u.Width = width;
	u.Height = height;
	u.Size = size;
	u.StagingOffset = static_cast<uint32_t>(staging_.size());
	staging_.insert(staging_.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
	textureUploads_.push_back(u);
}

void GraphicsDevice::QueueMipmapGeneration(Texture* target)
{
	mipmapRequests_.push_back(target);
}

void GraphicsDevice::CancelUploads(const Buffer* target)
{
	bufferUploads_.erase(std::remove_if(bufferUploads_.begin(), bufferUploads_.end(), [target](const PendingBufferUpload& u)
										{ return u.Target == target; }),
						 bufferUploads_.end());
	cycledBuffers_.erase(const_cast<Buffer*>(target));
}

void GraphicsDevice::CancelUploads(const Texture* target)
{
	textureUploads_.erase(std::remove_if(textureUploads_.begin(), textureUploads_.end(), [target](const PendingTextureUpload& u)
										 { return u.Target == target; }),
						  textureUploads_.end());
	mipmapRequests_.erase(std::remove(mipmapRequests_.begin(), mipmapRequests_.end(), target), mipmapRequests_.end());
}

void GraphicsDevice::FlushUploads(SDL_GPUCommandBuffer* commandBuffer)
{
	if (commandBuffer == nullptr)
	{
		return;
	}

	if (!bufferUploads_.empty() || !textureUploads_.empty())
	{
		const uint32_t size = static_cast<uint32_t>(staging_.size());
		if (transferBuffer_ == nullptr || transferBufferSize_ < size)
		{
			if (transferBuffer_ != nullptr)
			{
				SDL_ReleaseGPUTransferBuffer(device_, transferBuffer_);
			}
			uint32_t newSize = std::max<uint32_t>(size, 1024 * 1024);
			newSize = std::max<uint32_t>(newSize, transferBufferSize_ * 2);
			SDL_GPUTransferBufferCreateInfo info = {};
			info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
			info.size = newSize;
			transferBuffer_ = SDL_CreateGPUTransferBuffer(device_, &info);
			transferBufferSize_ = transferBuffer_ != nullptr ? newSize : 0;
		}

		void* mapped = transferBuffer_ != nullptr ? SDL_MapGPUTransferBuffer(device_, transferBuffer_, true) : nullptr;
		if (mapped != nullptr)
		{
			memcpy(mapped, staging_.data(), size);
			SDL_UnmapGPUTransferBuffer(device_, transferBuffer_);

			SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commandBuffer);
			for (const auto& u : textureUploads_)
			{
				SDL_GPUTextureTransferInfo src = {};
				src.transfer_buffer = transferBuffer_;
				src.offset = u.StagingOffset;
				SDL_GPUTextureRegion dst = {};
				dst.texture = u.GpuTexture;
				dst.mip_level = u.MipLevel;
				dst.w = u.Width;
				dst.h = u.Height;
				dst.d = 1;
				SDL_UploadToGPUTexture(pass, &src, &dst, false);
			}
			for (const auto& u : bufferUploads_)
			{
				SDL_GPUTransferBufferLocation src = {};
				src.transfer_buffer = transferBuffer_;
				src.offset = u.StagingOffset;
				SDL_GPUBufferRegion dst = {};
				dst.buffer = u.GpuBuffer;
				dst.offset = u.Offset;
				dst.size = u.Size;
				SDL_UploadToGPUBuffer(pass, &src, &dst, u.Cycle);
			}
			SDL_EndGPUCopyPass(pass);
		}
	}

	for (auto texture : mipmapRequests_)
	{
		SDL_GenerateMipmapsForGPUTexture(commandBuffer, texture->GetTexture());
	}

	staging_.clear();
	bufferUploads_.clear();
	textureUploads_.clear();
	mipmapRequests_.clear();
	cycledBuffers_.clear();
}

Effekseer::Backend::ShaderRef GraphicsDevice::CreateShader(const ShaderStageCode& vs, const ShaderStageCode& ps)
{
	auto ret = Effekseer::MakeRefPtr<Shader>();
	if (!ret->Init(this, vs, ps))
	{
		return nullptr;
	}
	return ret;
}

Effekseer::Backend::TextureRef GraphicsDevice::CreateTexture(SDL_GPUTexture* texture, SDL_GPUTextureFormat format, int32_t width, int32_t height)
{
	auto ret = Effekseer::MakeRefPtr<Texture>();
	if (!ret->Init(this, texture, format, width, height))
	{
		return nullptr;
	}
	return ret;
}

Effekseer::Backend::VertexBufferRef GraphicsDevice::CreateVertexBuffer(int32_t size, const void* initialData, bool isDynamic)
{
	auto ret = Effekseer::MakeRefPtr<VertexBuffer>();
	if (!ret->Init(this, size, initialData, isDynamic))
	{
		return nullptr;
	}
	return ret;
}

Effekseer::Backend::IndexBufferRef GraphicsDevice::CreateIndexBuffer(int32_t elementCount, const void* initialData, Effekseer::Backend::IndexBufferStrideType stride)
{
	auto ret = Effekseer::MakeRefPtr<IndexBuffer>();
	if (!ret->Init(this, elementCount, initialData, stride))
	{
		return nullptr;
	}
	return ret;
}

bool GraphicsDevice::UpdateVertexBuffer(Effekseer::Backend::VertexBufferRef& buffer, int32_t size, int32_t offset, const void* data)
{
	if (buffer == nullptr)
	{
		return false;
	}
	buffer->UpdateData(data, size, offset);
	return true;
}

bool GraphicsDevice::UpdateIndexBuffer(Effekseer::Backend::IndexBufferRef& buffer, int32_t size, int32_t offset, const void* data)
{
	if (buffer == nullptr)
	{
		return false;
	}
	buffer->UpdateData(data, size, offset);
	return true;
}

Effekseer::Backend::VertexLayoutRef GraphicsDevice::CreateVertexLayout(const Effekseer::Backend::VertexLayoutElement* elements, int32_t elementCount)
{
	auto ret = Effekseer::MakeRefPtr<VertexLayout>();
	if (!ret->Init(elements, elementCount))
	{
		return nullptr;
	}
	return ret;
}

Effekseer::Backend::TextureRef GraphicsDevice::CreateTexture(const Effekseer::Backend::TextureParameter& param, const Effekseer::CustomVector<uint8_t>& initialData)
{
	auto ret = Effekseer::MakeRefPtr<Texture>();
	if (!ret->Init(this, param, initialData))
	{
		return nullptr;
	}
	return ret;
}

} // namespace Backend
} // namespace EffekseerRendererSDLGPU
