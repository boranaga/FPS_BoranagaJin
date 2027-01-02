// Custom node of M_CCTVNightVision. Picture = the camera's picture (linear), UV = 0..1 over the screen.
float Light = dot(Picture.rgb, float3(0.3, 0.59, 0.11)) * Gain;
Light = pow(saturate(1.0 - exp(-Light)), 1.0 / 2.2);

// --- grain: a new pattern 15 times per second, stronger in the dark
uint3 Cell = uint3((uint2)(UV * float2(640.0, 360.0)), (uint)(Time * 15.0) & 1023u);
uint3 Hash = Rand3DPCG16((int3)Cell);
float Grain = (Hash.x + Hash.y) / 65535.0 - 1.0;
Light = saturate(Light + Grain * NoiseAmount * lerp(1.0, 0.35, Light));

// --- darker corners
Light *= 1.0 - 0.35 * smoothstep(0.6, 1.0, length((UV - 0.5) * 2.0) / 1.4142);

// --- brightness to the green of the goggles (sRGB values)
float3 Green = lerp(float3(0.0, 0.031, 0.0), float3(0.0, 0.373, 0.004), saturate(Light / 0.25));
Green = lerp(Green, float3(0.024, 0.569, 0.02), saturate((Light - 0.25) / 0.25));
Green = lerp(Green, float3(0.318, 0.808, 0.129), saturate((Light - 0.5) / 0.3));
Green = lerp(Green, float3(0.804, 1.0, 0.745), saturate((Light - 0.8) / 0.2));

// The screen glows, so the player's exposure makes it brighter again.
return pow(lerp(Green, Light.xxx, saturate(Mono)), 2.2) * 0.3 * Brightness;
