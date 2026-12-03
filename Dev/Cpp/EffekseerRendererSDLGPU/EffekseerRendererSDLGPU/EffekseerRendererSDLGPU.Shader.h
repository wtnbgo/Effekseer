#ifndef __EFFEKSEERRENDERER_SDLGPU_SHADER_H__
#define __EFFEKSEERRENDERER_SDLGPU_SHADER_H__

#include "GraphicsDevice.h"
#include <EffekseerRendererCommon/EffekseerRenderer.ShaderBase.h>
#include <vector>

namespace EffekseerRendererSDLGPU
{

/**
	@brief	A pair of shader stages, its vertex layout, and the CPU copies of its uniform data
			(pushed with SDL_PushGPU*UniformData for each draw)
*/
class Shader : public ::EffekseerRenderer::ShaderBase
{
	Backend::ShaderRef shader_;
	Backend::ShaderRef shaderOverride_;
	Backend::VertexLayoutRef vertexLayout_;
	std::vector<uint8_t> vertexConstantBuffer_;
	std::vector<uint8_t> pixelConstantBuffer_;

	Shader(Backend::ShaderRef shader, Backend::VertexLayoutRef vertexLayout);

public:
	~Shader() override = default;

	static Shader* Create(Effekseer::Backend::ShaderRef shader, Effekseer::Backend::VertexLayoutRef vertexLayout);

	void OverrideShader(::Effekseer::Backend::ShaderRef shader) override
	{
		shaderOverride_ = shader.DownCast<Backend::Shader>();
	}

	const Backend::ShaderRef& GetShader() const
	{
		return shaderOverride_ != nullptr ? shaderOverride_ : shader_;
	}

	const Backend::VertexLayoutRef& GetVertexLayout() const
	{
		return vertexLayout_;
	}

	void SetVertexConstantBufferSize(int32_t size) override
	{
		vertexConstantBuffer_.assign(static_cast<size_t>(size), 0);
	}
	void SetPixelConstantBufferSize(int32_t size) override
	{
		pixelConstantBuffer_.assign(static_cast<size_t>(size), 0);
	}
	int32_t GetVertexConstantBufferSize() const
	{
		return static_cast<int32_t>(vertexConstantBuffer_.size());
	}
	int32_t GetPixelConstantBufferSize() const
	{
		return static_cast<int32_t>(pixelConstantBuffer_.size());
	}
	void* GetVertexConstantBuffer() override
	{
		return vertexConstantBuffer_.data();
	}
	void* GetPixelConstantBuffer() override
	{
		return pixelConstantBuffer_.data();
	}

	//! Uniform data is copied when the draw is recorded, so nothing to do here
	void SetConstantBuffer() override
	{
	}
};

} // namespace EffekseerRendererSDLGPU

#endif
