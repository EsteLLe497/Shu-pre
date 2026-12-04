#pragma once

#include <functional>

struct VERTEX_3D
{
	XMFLOAT3 Position;
	XMFLOAT3 Normal;
	XMFLOAT4 Diffuse;
	XMFLOAT2 TexCoord;
};



struct MATERIAL
{
	XMFLOAT4	Ambient;
	XMFLOAT4	Diffuse;
	XMFLOAT4	Specular;
	XMFLOAT4	Emission;
	float		Shininess;
	BOOL		TextureEnable;
	float		AlphaCutoff;
	BOOL		AlphaBlend;
};



struct LIGHT
{
	BOOL		Enable;
	BOOL		Dummy[3];
	XMFLOAT4	Direction;
	XMFLOAT4	Diffuse;
	XMFLOAT4	Ambient;
};



class Renderer
{
private:

	static D3D_FEATURE_LEVEL       m_FeatureLevel;

	static ID3D11Device*           m_Device;
	static ID3D11DeviceContext*    m_DeviceContext;
    static thread_local ID3D11DeviceContext* m_UploadContext;
	static IDXGISwapChain*         m_SwapChain;
	static ID3D11RenderTargetView* m_RenderTargetView;
	static ID3D11DepthStencilView* m_DepthStencilView;
	static ID3D11ShaderResourceView* m_sceneDepth;

	static ID3D11Buffer*			m_WorldBuffer;
	static ID3D11Buffer*			m_ViewBuffer;
	static ID3D11Buffer*			m_ProjectionBuffer;
	static ID3D11Buffer*			m_MaterialBuffer;
	static ID3D11Buffer*			m_LightBuffer;
	static ID3D11Buffer*			m_CameraBuffer;
    static ID3D11Buffer*         m_ObjectOpacityBuffer;



	static ID3D11DepthStencilState* m_DepthStateEnable;
	static ID3D11DepthStencilState* m_DepthStateDisable;

	static ID3D11BlendState*		m_BlendState;
	static ID3D11BlendState*		m_BlendStateAdd;
	static ID3D11BlendState*		m_BlendStateATC;



public:
	static void Init(bool highPrecisionDepth = false);
	static void Uninit();
	static void Begin(const float* clearColor = nullptr);
	static void End();

	static void SetDepthEnable(bool Enable);
	static void SetATCEnable(bool Enable);
	static void SetAddBlendEnable(bool Enable);
	static void SetWorldViewProjection2D();
	static void SetWorldMatrix(XMMATRIX WorldMatrix);
	static void SetViewMatrix(XMMATRIX ViewMatrix);
	static void SetProjectionMatrix(XMMATRIX ProjectionMatrix);
	static void SetMaterial(MATERIAL Material);
	static void SetLight(LIGHT Light);
	static void SetCameraPosition(Vector3 camera);
    static void SetObjectOpacity(float opacity);

    // Graphics Lab の描画先と深度バッファ取得 担当:ozawa souma        日付:2026/11/28
    static ID3D11RenderTargetView* backBuffer() { return m_RenderTargetView; }
    static ID3D11DepthStencilView* depthTarget() { return m_DepthStencilView; }
	static ID3D11ShaderResourceView* sceneDepth() { return m_sceneDepth; }
	static ID3D11Device* GetDevice( void ){ return m_Device; }
    static ID3D11DeviceContext* GetDeviceContext()
    {
        return m_UploadContext ? m_UploadContext : m_DeviceContext;
    }
    static HRESULT recordResourceUploads(const std::function<void()>& load,
        ID3D11CommandList** commands);



	static void CreateVertexShader(ID3D11VertexShader** VertexShader, ID3D11InputLayout** VertexLayout, const char* FileName,
        bool instanced = false);
	static void CreatePixelShader(ID3D11PixelShader** PixelShader, const char* FileName);
};
