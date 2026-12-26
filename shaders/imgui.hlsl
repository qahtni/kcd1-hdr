// the two shaders of Dear ImGui's D3D11 backend (MIT), compiled ahead so the plugin needs no d3dcompiler_47.dll
cbuffer vertexBuffer : register(b0) { float4x4 ProjectionMatrix; };
struct VS_INPUT { float2 pos : POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
struct PS_INPUT { float4 pos : SV_POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
sampler sampler0 : register(s0); Texture2D texture0 : register(t0);
PS_INPUT vs(VS_INPUT i) { PS_INPUT o; o.pos = mul(ProjectionMatrix, float4(i.pos.xy, 0, 1)); o.col = i.col; o.uv = i.uv; return o; }
float4 ps(PS_INPUT i) : SV_Target { return i.col * texture0.Sample(sampler0, i.uv); }
