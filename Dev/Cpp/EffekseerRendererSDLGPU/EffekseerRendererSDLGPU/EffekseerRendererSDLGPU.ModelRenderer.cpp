#include "EffekseerRendererSDLGPU.ModelRenderer.h"

namespace EffekseerRendererSDLGPU
{

ModelRenderer::ModelRenderer(RendererImplemented* renderer,
							 Shader* shaderAdLit,
							 Shader* shaderAdUnlit,
							 Shader* shaderAdDistortion,
							 Shader* shaderLit,
							 Shader* shaderUnlit,
							 Shader* shaderDistortion)
	: renderer_(renderer)
	, shaderAdLit_(shaderAdLit)
	, shaderAdUnlit_(shaderAdUnlit)
	, shaderAdDistortion_(shaderAdDistortion)
	, shaderLit_(shaderLit)
	, shaderUnlit_(shaderUnlit)
	, shaderDistortion_(shaderDistortion)
{
	for (auto shader : {shaderAdLit_, shaderAdUnlit_})
	{
		shader->SetVertexConstantBufferSize(sizeof(::EffekseerRenderer::ModelRendererAdvancedVertexConstantBuffer<InstanceCount>));
		shader->SetPixelConstantBufferSize(sizeof(::EffekseerRenderer::PixelConstantBuffer));
	}
	shaderAdDistortion_->SetVertexConstantBufferSize(sizeof(::EffekseerRenderer::ModelRendererAdvancedVertexConstantBuffer<InstanceCount>));
	shaderAdDistortion_->SetPixelConstantBufferSize(sizeof(::EffekseerRenderer::PixelConstantBufferDistortion));

	for (auto shader : {shaderLit_, shaderUnlit_})
	{
		shader->SetVertexConstantBufferSize(sizeof(::EffekseerRenderer::ModelRendererVertexConstantBuffer<InstanceCount>));
		shader->SetPixelConstantBufferSize(sizeof(::EffekseerRenderer::PixelConstantBuffer));
	}
	shaderDistortion_->SetVertexConstantBufferSize(sizeof(::EffekseerRenderer::ModelRendererVertexConstantBuffer<InstanceCount>));
	shaderDistortion_->SetPixelConstantBufferSize(sizeof(::EffekseerRenderer::PixelConstantBufferDistortion));

	VertexType = EffekseerRenderer::ModelRendererVertexType::Instancing;

	graphicsDevice_ = renderer_->GetGraphicsDevice();
}

ModelRenderer::~ModelRenderer()
{
	ES_SAFE_DELETE(shaderLit_);
	ES_SAFE_DELETE(shaderUnlit_);
	ES_SAFE_DELETE(shaderDistortion_);
	ES_SAFE_DELETE(shaderAdLit_);
	ES_SAFE_DELETE(shaderAdUnlit_);
	ES_SAFE_DELETE(shaderAdDistortion_);
}

ModelRendererRef ModelRenderer::Create(RendererImplemented* renderer, const FixedShader* fixedShader)
{
	const auto& gd = renderer->GetGraphicsDeviceInternal();
	auto layout = EffekseerRenderer::GetModelRendererVertexLayout(renderer->GetGraphicsDevice());

	auto create = [&](const Backend::ShaderStageCode& vs, const Backend::ShaderStageCode& ps) -> Shader*
	{
		auto shader = gd->CreateShader(vs, ps);
		if (shader == nullptr || layout == nullptr)
		{
			return nullptr;
		}
		return Shader::Create(shader, layout);
	};

	Shader* lit = create(fixedShader->ModelLit_VS, fixedShader->ModelLit_PS);
	Shader* unlit = create(fixedShader->ModelUnlit_VS, fixedShader->ModelUnlit_PS);
	Shader* distortion = create(fixedShader->ModelDistortion_VS, fixedShader->ModelDistortion_PS);
	Shader* adLit = create(fixedShader->AdvancedModelLit_VS, fixedShader->AdvancedModelLit_PS);
	Shader* adUnlit = create(fixedShader->AdvancedModelUnlit_VS, fixedShader->AdvancedModelUnlit_PS);
	Shader* adDistortion = create(fixedShader->AdvancedModelDistortion_VS, fixedShader->AdvancedModelDistortion_PS);

	if (lit == nullptr || unlit == nullptr || distortion == nullptr || adLit == nullptr || adUnlit == nullptr || adDistortion == nullptr)
	{
		ES_SAFE_DELETE(lit);
		ES_SAFE_DELETE(unlit);
		ES_SAFE_DELETE(distortion);
		ES_SAFE_DELETE(adLit);
		ES_SAFE_DELETE(adUnlit);
		ES_SAFE_DELETE(adDistortion);
		return nullptr;
	}

	return ModelRendererRef(new ModelRenderer(renderer, adLit, adUnlit, adDistortion, lit, unlit, distortion));
}

void ModelRenderer::BeginRendering(const NodeParameter& parameter, int32_t count, void* userData)
{
	BeginRendering_(renderer_, parameter, count, userData);
}

void ModelRenderer::Rendering(const NodeParameter& parameter, const InstanceParameter& instanceParameter, void* userData)
{
	Rendering_<RendererImplemented>(renderer_, parameter, instanceParameter, userData);
}

void ModelRenderer::EndRendering(const NodeParameter& parameter, void* userData)
{
	if (!parameter.IsExternalMode && parameter.ModelIndex < 0)
	{
		return;
	}

	Effekseer::ModelRef model = nullptr;
	if (parameter.IsExternalMode)
	{
		model = parameter.ExternalModel;
	}
	else if (parameter.IsProceduralMode)
	{
		model = parameter.EffectPointer->GetProceduralModel(parameter.ModelIndex);
	}
	else
	{
		model = parameter.EffectPointer->GetModel(parameter.ModelIndex);
	}

	if (model == nullptr)
	{
		return;
	}

	// creates the model's buffers on first use; their data is uploaded at the next flush
	model->StoreBufferToGPU(graphicsDevice_.Get());
	if (!model->GetIsBufferStoredOnGPU())
	{
		return;
	}

	if (renderer_->GetRenderMode() == Effekseer::RenderMode::Wireframe)
	{
		model->GenerateWireIndexBuffer(graphicsDevice_.Get());
		if (!model->GetIsWireIndexBufferGenerated())
		{
			return;
		}
	}

	EndRendering_<RendererImplemented, Shader, Effekseer::Model, true, InstanceCount>(
		renderer_, shaderAdLit_, shaderAdUnlit_, shaderAdDistortion_, shaderLit_, shaderUnlit_, shaderDistortion_, parameter, userData);
}

} // namespace EffekseerRendererSDLGPU
