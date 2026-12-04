#ifndef __EFFEKSEERRENDERER_SDLGPU_GRAPHICS_DEVICE_H__
#define __EFFEKSEERRENDERER_SDLGPU_GRAPHICS_DEVICE_H__

#include "EffekseerRendererSDLGPU.Base.Pre.h"
#include <Effekseer.h>
#include <set>
#include <vector>

namespace EffekseerRendererSDLGPU
{
namespace Backend
{

class GraphicsDevice;
class VertexBuffer;
class IndexBuffer;
class Texture;
class Shader;
class VertexLayout;

using GraphicsDeviceRef = Effekseer::RefPtr<GraphicsDevice>;
using VertexBufferRef = Effekseer::RefPtr<VertexBuffer>;
using IndexBufferRef = Effekseer::RefPtr<IndexBuffer>;
using TextureRef = Effekseer::RefPtr<Texture>;
using ShaderRef = Effekseer::RefPtr<Shader>;
using VertexLayoutRef = Effekseer::RefPtr<VertexLayout>;

/**
	@brief	A GPU buffer. Writes are copied to a staging area and uploaded to the GPU
			in the next copy pass (GraphicsDevice::FlushUploads), because SDL_GPU forbids
			copies inside a render pass and the renderer writes vertices between draws.
*/
class Buffer
{
protected:
	GraphicsDevice* graphicsDevice_ = nullptr;
	SDL_GPUBuffer* buffer_ = nullptr;
	int32_t size_ = 0;
	bool isDynamic_ = false;

public:
	~Buffer();
	bool InitBuffer(GraphicsDevice* graphicsDevice, SDL_GPUBufferUsageFlags usage, int32_t size, bool isDynamic, const void* initialData);
	void UpdateBuffer(const void* src, int32_t size, int32_t offset);

	SDL_GPUBuffer* GetBuffer() const
	{
		return buffer_;
	}
};

class VertexBuffer : public Effekseer::Backend::VertexBuffer, public Buffer
{
public:
	bool Init(GraphicsDevice* graphicsDevice, int32_t size, const void* initialData, bool isDynamic);
	void UpdateData(const void* src, int32_t size, int32_t offset) override;
};

class IndexBuffer : public Effekseer::Backend::IndexBuffer, public Buffer
{
public:
	bool Init(GraphicsDevice* graphicsDevice, int32_t elementCount, const void* initialData, Effekseer::Backend::IndexBufferStrideType stride);
	void UpdateData(const void* src, int32_t size, int32_t offset) override;

	SDL_GPUIndexElementSize GetElementSize() const
	{
		return strideType_ == Effekseer::Backend::IndexBufferStrideType::Stride4 ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT;
	}
};

class Texture : public Effekseer::Backend::Texture
{
	GraphicsDevice* graphicsDevice_ = nullptr;
	SDL_GPUTexture* texture_ = nullptr;
	SDL_GPUTextureFormat format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
	bool isExternal_ = false;

public:
	~Texture() override;

	bool Init(GraphicsDevice* graphicsDevice, const Effekseer::Backend::TextureParameter& param, const Effekseer::CustomVector<uint8_t>& initialData);

	//! Wrap a texture owned by the application (not released by this object)
	bool Init(GraphicsDevice* graphicsDevice, SDL_GPUTexture* texture, SDL_GPUTextureFormat format, int32_t width, int32_t height);

	SDL_GPUTexture* GetTexture() const
	{
		return texture_;
	}
	SDL_GPUTextureFormat GetFormat() const
	{
		return format_;
	}
};

struct VertexLayoutElementInfo
{
	SDL_GPUVertexElementFormat Format;
	uint32_t Offset;
};

class VertexLayout : public Effekseer::Backend::VertexLayout
{
	std::vector<VertexLayoutElementInfo> elements_;

public:
	bool Init(const Effekseer::Backend::VertexLayoutElement* elements, int32_t elementCount);

	const std::vector<VertexLayoutElementInfo>& GetElements() const
	{
		return elements_;
	}
};

/**
	@brief	Compiled code of one shader stage, as stored in ShaderHeader/ or supplied by the application
*/
struct ShaderStageCode
{
	const uint8_t* SPIRV = nullptr;
	size_t SPIRVSize = 0;
	const uint8_t* DXIL = nullptr;
	size_t DXILSize = 0;
	const uint8_t* MSL = nullptr; //!< MSL source text (not null-terminated), entry point main0
	size_t MSLSize = 0;
	uint32_t NumSamplers = 0;
	uint32_t NumUniformBuffers = 0;
};

class Shader : public Effekseer::Backend::Shader
{
	GraphicsDevice* graphicsDevice_ = nullptr;
	SDL_GPUShader* vertexShader_ = nullptr;
	SDL_GPUShader* pixelShader_ = nullptr;
	uint32_t pixelSamplerCount_ = 0;

public:
	~Shader() override;

	bool Init(GraphicsDevice* graphicsDevice, const ShaderStageCode& vs, const ShaderStageCode& ps);

	SDL_GPUShader* GetVertexShader() const
	{
		return vertexShader_;
	}
	SDL_GPUShader* GetPixelShader() const
	{
		return pixelShader_;
	}
	uint32_t GetPixelSamplerCount() const
	{
		return pixelSamplerCount_;
	}
};

class GraphicsDevice : public Effekseer::Backend::GraphicsDevice
{
	struct PendingBufferUpload
	{
		Buffer* Target;
		SDL_GPUBuffer* GpuBuffer;
		uint32_t Offset;
		uint32_t Size;
		uint32_t StagingOffset;
		bool Cycle;
	};

	struct PendingTextureUpload
	{
		Texture* Target;
		SDL_GPUTexture* GpuTexture;
		uint32_t MipLevel;
		uint32_t Width;
		uint32_t Height;
		uint32_t Size;
		uint32_t StagingOffset;
	};

	SDL_GPUDevice* device_ = nullptr;
	std::vector<uint8_t> staging_;
	std::vector<PendingBufferUpload> bufferUploads_;
	std::vector<PendingTextureUpload> textureUploads_;
	std::vector<Texture*> mipmapRequests_;
	std::set<Buffer*> cycledBuffers_;
	SDL_GPUTransferBuffer* transferBuffer_ = nullptr;
	uint32_t transferBufferSize_ = 0;

public:
	GraphicsDevice(SDL_GPUDevice* device);
	~GraphicsDevice() override;

	SDL_GPUDevice* GetDevice() const
	{
		return device_;
	}

	//! Upload everything written since the last call (copy pass) and generate requested mipmaps.
	//! Must be called outside of any pass.
	void FlushUploads(SDL_GPUCommandBuffer* commandBuffer);

	void QueueBufferUpload(Buffer* target, SDL_GPUBuffer* buffer, const void* data, uint32_t size, uint32_t offset, bool allowCycle);
	void QueueTextureUpload(Texture* target, SDL_GPUTexture* texture, uint32_t mipLevel, uint32_t width, uint32_t height, const void* data, uint32_t size);
	void QueueMipmapGeneration(Texture* target);
	void CancelUploads(const Buffer* target);
	void CancelUploads(const Texture* target);

	Effekseer::Backend::ShaderRef CreateShader(const ShaderStageCode& vs, const ShaderStageCode& ps);

	Effekseer::Backend::TextureRef CreateTexture(SDL_GPUTexture* texture, SDL_GPUTextureFormat format, int32_t width, int32_t height);

	// Effekseer::Backend::GraphicsDevice
	Effekseer::Backend::VertexBufferRef CreateVertexBuffer(int32_t size, const void* initialData, bool isDynamic) override;
	Effekseer::Backend::IndexBufferRef CreateIndexBuffer(int32_t elementCount, const void* initialData, Effekseer::Backend::IndexBufferStrideType stride) override;
	bool UpdateVertexBuffer(Effekseer::Backend::VertexBufferRef& buffer, int32_t size, int32_t offset, const void* data) override;
	bool UpdateIndexBuffer(Effekseer::Backend::IndexBufferRef& buffer, int32_t size, int32_t offset, const void* data) override;
	Effekseer::Backend::VertexLayoutRef CreateVertexLayout(const Effekseer::Backend::VertexLayoutElement* elements, int32_t elementCount) override;
	Effekseer::Backend::TextureRef CreateTexture(const Effekseer::Backend::TextureParameter& param, const Effekseer::CustomVector<uint8_t>& initialData) override;

	std::string GetDeviceName() const override
	{
		return "SDLGPU";
	}
};

SDL_GPUTextureFormat ConvertTextureFormat(Effekseer::Backend::TextureFormatType format);

} // namespace Backend
} // namespace EffekseerRendererSDLGPU

#endif
