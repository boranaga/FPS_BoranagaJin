// Custom node of M_GasMaskView. Scene = screen after tonemapping (sRGB values), UV = 0..1 over the view.
// Lengths are in screen heights of a 16:9 screen, so the window fits every screen.
float2 Screen = (UV - 0.5) * float2(1.7778, 1.0);
// The mask moves with the camera: P = this pixel as seen from the moved and tilted mask. Tilt is clockwise.
float TiltSin, TiltCos;
sincos(Tilt, TiltSin, TiltCos);
float2 P = Screen - float2(MoveX, MoveY);
P = float2(P.x * TiltCos + P.y * TiltSin, P.y * TiltCos - P.x * TiltSin);

// --- distance to the edge of the window: negative = glass, positive = frame
float D = -1.0;
if (LensCount > 0.5)
{
    float2 Lens = 1e3;
    for (int i = 0; i < (LensCount > 1.5 ? 2 : 1); ++i)
    {
        float Center = LensCount > 1.5 ? (i - 0.5) * Spacing : 0.0;
        float2 Q = abs(P - float2(Center, 0.0)) - float2(HalfWidth, HalfHeight) + CornerRadius;
        Lens[i] = length(max(Q, 0.0)) + min(max(Q.x, Q.y), 0.0) - CornerRadius;
    }
    float K = saturate(0.5 + 0.5 * (Lens.y - Lens.x) / Blend);
    D = lerp(Lens.y, Lens.x, K) - Blend * K * (1.0 - K);
    if (NoseHeight > 0.0)
    {
        // The nose piece: a wide round shape from below that is cut out of the glass.
        float Nose = 0.2 - length((P - float2(0.0, 0.7 - NoseHeight)) / float2(1.35, 1.0));
        K = saturate(0.5 + 0.5 * (D - Nose) / Blend);
        D = lerp(Nose, D, K) + Blend * K * (1.0 - K);
    }
}
else
{
    // No frame: the edge of the screen, so that the fog still has something to start from.
    float2 Q = abs(P) - float2(0.8889, 0.5);
    D = min(max(Q.x, Q.y), -0.001);
}
// Putting it on: the frame closes in from the sides.
D -= 0.15 * (1.0 - Power);
float In = max(-D, 0.0);

// --- fog: comes in from the frame, more at the bottom where the breath comes from, with an uneven border
float Uneven = 0.0;
float Cells = 5.0;
float Weight = 0.55;
for (int o = 0; o < 4; ++o)
{
    float2 Pos = P * Cells + 37.0;
    float2 F = frac(Pos);
    int2 I = (int2)floor(Pos);
    F = F * F * (3.0 - 2.0 * F);
    float A = Rand3DPCG16(int3(I, o)).x / 65535.0;
    float B = Rand3DPCG16(int3(I + int2(1, 0), o)).x / 65535.0;
    float C = Rand3DPCG16(int3(I + int2(0, 1), o)).x / 65535.0;
    float E = Rand3DPCG16(int3(I + int2(1, 1), o)).x / 65535.0;
    Uneven += Weight * (lerp(lerp(A, B, F.x), lerp(C, E, F.x), F.y) * 2.0 - 1.0);
    Cells *= 2.3;
    Weight *= 0.55;
}
float Low = saturate((P.y + 0.15) / 0.6);
float Fog = 1.0 - saturate(In / max(FogReach * (0.35 + 0.9 * Low), 0.001) + 0.4 * Uneven * saturate(In / 0.02));
Fog = Fog * Fog * (3.0 - 2.0 * Fog) * FogOpacity;
// The middle always stays clear.
Fog *= smoothstep(ClearRadius, ClearRadius + 0.15, length(Screen));

// --- light around this pixel. Frame, reflections and fog only show the light of the room, so they do not glow in the dark.
float2 ToUV = float2(1.0 / 1.7778, 1.0);
float3 Blur = 0.0;
float3 Glow = 0.0;
// Every pixel turns the samples its own way: fine grain like tiny drops instead of copies of small lights.
float Turn = Rand3DPCG16(int3((int2)(UV * View.ViewSizeAndInvSize.xy), 9)).x / 65535.0;
for (int t = 0; t < 16; ++t)
{
    float R = sqrt((t + 0.5) / 16.0);
    float Angle = t * 2.39996 + Turn * 6.2832;
    float2 Dir = float2(cos(Angle), sin(Angle)) * R * ToUV;
    Blur += SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(UV + Dir * 0.018, 0.001, 0.999), 14), 14, true).rgb;
    Glow += SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(UV * 0.8 + 0.1 + Dir * 0.2, 0.001, 0.999), 14), 14, true).rgb;
}
Blur /= 16.0;
Glow /= 16.0;
float Light = dot(Glow, float3(0.3, 0.59, 0.11));

// --- glass: light bends at the edge, slight tint, darker towards the frame, two faint streaks away from the middle
// Two lenses meet near the middle, where the view has to stay true.
float Away = smoothstep(0.1, 0.3, length(Screen));
float Bend = Away * (1.0 - saturate(In / 0.07));
float2 BentUV = clamp(UV - normalize(Screen + 0.0001) * ToUV * 0.03 * Bend * Bend * GlassAmount, 0.001, 0.999);
float3 Glass = SceneTextureLookup(ViewportUVToSceneTextureUV(BentUV, 14), 14, false).rgb;
Glass *= lerp(1.0, float3(0.955, 0.985, 0.98), saturate(GlassAmount));
float Slant = P.x * 0.85 + P.y * 0.5;
float Streak = exp(-pow((Slant + 0.62) / 0.045, 2.0)) + 0.6 * exp(-pow((Slant + 0.51) / 0.014, 2.0)) + 0.5 * exp(-pow((Slant - 0.66) / 0.03, 2.0));
Glass += Streak * 0.10 * GlassAmount * (0.35 + 0.65 * saturate(0.5 - P.y)) * Glow;
Glass = lerp(Glass, Blur * 0.45 + float3(0.92, 0.97, 1.0) * (0.025 + 0.6 * pow(max(Light, 0.0), 0.7)), Fog);
if (LensCount > 0.5) Glass *= 1.0 - 0.4 * Away * (1.0 - smoothstep(0.0, 0.09, In));

// --- frame: dark rubber with a lit inner lip and a softer second ridge
float3 Frame = 0.012 + Glow * 0.05;
Frame += Glow * (0.22 * exp(-pow((D - 0.011) / 0.005, 2.0)) + 0.06 * exp(-pow((D - 0.045) / 0.018, 2.0)));
float Cover = LensCount > 0.5 ? smoothstep(-0.0015, 0.0015, D) : 0.0;
float3 Result = lerp(Glass, Frame, Cover);
return lerp(Scene.rgb, Result, saturate(Power * 1.5) * (1.0 - ScreenFade));
