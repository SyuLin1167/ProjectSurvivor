#include "Common.hlsli"

float4 main(PixelInput input) : SV_Target
{
    return Source.Sample(PointSampler, input.UV);
}
