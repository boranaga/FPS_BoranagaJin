// Heat at the edge of the screen while the player burns. Amount 0..1. Used by create_molotov.py.
float2 p = UV * 2.0 - 1.0;
float2 q = float2(UV.x * 7.0, UV.y * 4.0 + Time * 1.6);
float flicker = 0.5 + 0.25 * sin(q.x * 2.1 + Time * 5.0 + 1.7 * sin(q.y)) + 0.25 * sin(q.x * 4.7 - Time * 7.3 + 2.3 * sin(q.y * 1.9));
// Stronger at the bottom, where the flames are. The middle stays free.
float edge = max(abs(p.x), p.y > 0.0 ? p.y * 1.08 : -p.y * 0.85);
float mask = smoothstep(0.62 - 0.12 * flicker, 1.12, edge) * saturate(Amount);
float3 fire = lerp(float3(0.75, 0.10, 0.01), float3(1.0, 0.45, 0.08), flicker * mask);
return lerp(Scene.rgb, fire, 0.75 * mask) + 0.10 * mask * fire;
