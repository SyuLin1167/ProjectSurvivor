Texture2D Source : register(t0);
SamplerState PointSampler : register(s0);
struct PixelInput
{
    float4 Position : SV_Position;
    float4 Diffuse : COLOR0;
    float4 Specular : COLOR1;
    float2 UV : TEXCOORD0;
    float2 UV1 : TEXCOORD1;
};

cbuffer Lab : register(b8)
{
    float2 TextureSize;
    float2 TexelSize;
    float Time;
    float EffectStrength;
    float2 Padding;
    float4 EffectColor;
};
