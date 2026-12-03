#ifndef __EFFEKSEERRENDERER_SDLGPU_MODEL_RENDERER_H__
#define __EFFEKSEERRENDERER_SDLGPU_MODEL_RENDERER_H__

#include "EffekseerRendererSDLGPU.RendererImplemented.h"
#include <EffekseerRendererCommon/EffekseerRenderer.ModelRendererBase.h>

namespace EffekseerRendererSDLGPU
{

class ModelRenderer;
using ModelRendererRef = ::Effekseer::RefPtr<ModelRenderer>;

class ModelRenderer : public ::EffekseerRenderer::ModelRendererBase
{
public:
	//! instances drawn in one call (the size of the arrays in the model vertex shaders, __INST__)
	static const int32_t InstanceCount = 40;

private:
	RendererImplemented* renderer_;
	Shader* shaderAdLit_;
	Shader* shaderAdUnlit_;
	Shader* shaderAdDistortion_;
	Shader* shaderLit_;
	Shader* shaderUnlit_;
	Shader* shaderDistortion_;
	Effekseer::Backend::GraphicsDeviceRef graphicsDevice_;

	ModelRenderer(RendererImplemented* renderer,
				  Shader* shaderAdLit,
				  Shader* shaderAdUnlit,
				  Shader* shaderAdDistortion,
				  Shader* shaderLit,
				  Shader* shaderUnlit,
				  Shader* shaderDistortion);

public:
	~ModelRenderer() override;

	static ModelRendererRef Create(RendererImplemented* renderer, const FixedShader* fixedShader);

	void BeginRendering(const NodeParameter& parameter, int32_t count, void* userData) override;
	void Rendering(const NodeParameter& parameter, const InstanceParameter& instanceParameter, void* userData) override;
	void EndRendering(const NodeParameter& parameter, void* userData) override;
};

} // namespace EffekseerRendererSDLGPU

#endif
