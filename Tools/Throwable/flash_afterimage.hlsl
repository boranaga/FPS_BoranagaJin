// Scene: the current picture, already with the white screen. Picture: the frame of the flash before the tonemapper (linear).
float2 texel = View.ViewSizeAndInvSize.zw;
float aspect = texel.y / texel.x;
float3 image = 0;
for (int i = 0; i < 24; ++i)
{
    float r = sqrt((i + 0.5) / 24.0) * BlurRadius;
    float a = i * 2.39996;
    float3 c = max(Texture2DSampleLevel(Picture, PictureSampler, UV + r * float2(cos(a) / aspect, sin(a)), 0).rgb, 0);
    // Soft limit instead of the tonemapper, so that surfaces right next to the flash keep their shape.
    c /= 2.0 + dot(c, float3(0.3, 0.59, 0.11));
    image += pow(saturate(c), 1.0 / 2.2);
}
image /= 24.0;

// The flash itself: a bright core with an uneven edge.
float2 to = (UV - FlashUV.xy) * float2(aspect, 1);
float angle = atan2(to.y, to.x);
float edge = SpotRadius * (1.0 + 0.22 * sin(angle * 5.0 + 1.0) + 0.14 * sin(angle * 11.0 + 2.0));
float spot = SpotRadius > 0 ? exp(-dot(to, to) / max(edge * edge, 1e-6)) : 0;
image = saturate(image + spot * 1.6 * float3(1.0, 0.98, 0.9));

// Bright parts stay longest.
float bright = smoothstep(0.8, 1.1, dot(image, float3(0.3, 0.59, 0.11)));
float keep = saturate(Fade * lerp(1.0, 2.2, bright)) * Opacity;
return lerp(Scene.rgb, lerp(image, FadeColor.rgb, FadeAmount), keep);
