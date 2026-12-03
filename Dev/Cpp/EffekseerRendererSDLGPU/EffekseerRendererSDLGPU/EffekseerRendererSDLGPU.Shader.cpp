#include "EffekseerRendererSDLGPU.Shader.h"

namespace EffekseerRendererSDLGPU
{

Shader::Shader(Backend::ShaderRef shader, Backend::VertexLayoutRef vertexLayout)
	: shader_(shader)
	, vertexLayout_(vertexLayout)
{
}

Shader* Shader::Create(Effekseer::Backend::ShaderRef shader, Effekseer::Backend::VertexLayoutRef vertexLayout)
{
	auto s = shader.DownCast<Backend::Shader>();
	auto vl = vertexLayout.DownCast<Backend::VertexLayout>();
	if (s == nullptr || vl == nullptr)
	{
		return nullptr;
	}
	return new Shader(s, vl);
}

} // namespace EffekseerRendererSDLGPU
