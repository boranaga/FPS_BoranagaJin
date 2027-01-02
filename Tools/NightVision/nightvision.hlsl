// Custom node of M_NightVision. Scene = screen after tonemapping (sRGB values), UV = 0..1 over the view.
float Aspect = View.ViewSizeAndInvSize.x * View.ViewSizeAndInvSize.w;
float2 P = (UV - 0.5) * float2(Aspect, 1.0);

// --- lens: 1 = visible, 0 = outside. Lengths are in screen heights.
float Lens = 1.0;
if (ShapeMode > 1.5)
{
    Lens = Mask;
}
else if (ShapeMode > 0.5)
{
    float D = 1e5;
    if (LensCount > 0.5)
    {
        float Step = LensCount > 2.5 ? min(LensSpacing * max(Aspect / 1.7778, 1.0), max(1.8 * LensRadius, LensSpacing)) : LensSpacing;
        for (int i = 0; i < (int)(LensCount + 0.5); ++i)
            D = min(D, length(P - float2((i - (LensCount - 1.0) * 0.5) * Step, 0.0)) - LensRadius);
    }
    else
    {
        float2 Q = abs(P) - float2(LensHalfWidth, LensHalfHeight) + LensRadius;
        D = length(max(Q, 0.0)) + min(max(Q.x, Q.y), 0.0) - LensRadius;
    }
    Lens = (1.0 - smoothstep(-LensSoftness, 0.0, D)) * (1.0 - 0.35 * saturate((D + 0.1) / 0.1));
}
else
{
    float Corner = length((UV - 0.5) * 2.0) / 1.4142;
    Lens = 1.0 - 0.45 * smoothstep(0.6, 1.0, Corner);
}

// --- grain: 540 cells per screen height at every resolution, a new pattern 24 times per second, stronger in the dark
float Light = dot(Scene.rgb, float3(0.3, 0.59, 0.11));
uint3 Cell = uint3((uint2)((UV * float2(Aspect, 1.0)) * 540.0), (uint)(Time * 24.0) & 1023u);
uint3 Hash = Rand3DPCG16((int3)Cell);
float Grain = (Hash.x + Hash.y) / 65535.0 - 1.0;
Light = saturate(Light + Grain * NoiseAmount * lerp(1.0, 0.35, saturate(Light)) * (1.0 - BlackFade)) * Signal;

// --- brightness to green, over yellow green to almost white
float3 Green = lerp(float3(0.0, 0.031, 0.0) * (1.0 - BlackFade), float3(0.0, 0.373, 0.004), saturate(Light / 0.25));
Green = lerp(Green, float3(0.024, 0.569, 0.02), saturate((Light - 0.25) / 0.25));
Green = lerp(Green, float3(0.318, 0.808, 0.129), saturate((Light - 0.5) / 0.3));
Green = lerp(Green, float3(0.804, 1.0, 0.745), saturate((Light - 0.8) / 0.2));
return lerp(Scene.rgb, Green * Lens, saturate(Power));
