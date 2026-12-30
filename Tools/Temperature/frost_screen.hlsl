// Custom node of M_FrostScreen: ice grows from the edge of the view while the player gets cold. Amount 0..1.
// Scene = screen after tonemapping, UV = 0..1 over the view.
float2 P = (UV - 0.5) * float2(1.7778, 1.0);

// Needles: two layers of stretched cells, plus a rough grain.
float Ice = 0.0;
float Weight = 0.6;
float Cells = 9.0;
for (int o = 0; o < 4; ++o)
{
    float Turn = 0.9 + 1.7 * o;
    float2 Pos = float2(P.x * cos(Turn) + P.y * sin(Turn), (P.y * cos(Turn) - P.x * sin(Turn)) * 2.6) * Cells + 41.0;
    float2 F = frac(Pos);
    int2 I = (int2)floor(Pos);
    F = F * F * (3.0 - 2.0 * F);
    float A = Rand3DPCG16(int3(I, o)).x / 65535.0;
    float B = Rand3DPCG16(int3(I + int2(1, 0), o)).x / 65535.0;
    float C = Rand3DPCG16(int3(I + int2(0, 1), o)).x / 65535.0;
    float E = Rand3DPCG16(int3(I + int2(1, 1), o)).x / 65535.0;
    // Ridges are thin and sharp like crystals.
    Ice += Weight * (1.0 - abs(2.0 * lerp(lerp(A, B, F.x), lerp(C, E, F.x), F.y) - 1.0));
    Cells *= 2.1;
    Weight *= 0.6;
}
Ice = saturate(Ice / 1.3);

// Distance to the edge, corners first. The middle always stays clear.
float2 Edge = abs(P) / float2(0.8889, 0.5);
float Near = pow(pow(Edge.x, 4.0) + pow(Edge.y, 4.0), 0.25);
float Power = saturate(Amount);
float Start = lerp(1.05, 0.55, Power);
float Mask = saturate((Near - Start + 0.28 * (Ice - 0.55)) / 0.34);
Mask = Mask * Mask * (3.0 - 2.0 * Mask) * smoothstep(0.0, 0.15, Power) * (1.0 - ScreenFade);

// Ice only shows the light of the room: it takes the light around the pixel, so it does not glow in the dark.
float3 Light = 0.0;
for (int i = 0; i < 12; ++i)
{
    float R = 0.09 * sqrt((i + 0.5) / 12.0);
    float2 To = UV + R * float2(cos(i * 2.39996) / 1.7778, sin(i * 2.39996));
    Light += SceneTextureLookup(ViewportUVToSceneTextureUV(saturate(To), 14), 14, false).rgb;
}
Light /= 12.0;
float Grey = dot(Light, float3(0.3, 0.59, 0.11));
float3 Frost = (Grey * 0.8 + 0.38 * sqrt(max(Grey, 0.0))) * (0.55 + 0.75 * Ice) * float3(0.86, 0.95, 1.05) + 0.02 * Ice;
return lerp(Scene.rgb, Frost, 0.9 * Mask);
