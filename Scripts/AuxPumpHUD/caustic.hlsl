// Faint moving water light laid over the blue of the charge bar. Drawn at the bar's full width and
// clipped to the charge, so the pattern holds still while the bar fills.
float2 p = UV * float2(Width, Height) / TileSize;
float t = T * FlowSpeed;
p += 0.010 * float2(sin(p.y * 38.0 + t * 1.3), sin(p.x * 21.0 + t * 0.9));
float a = Texture2DSampleBias(Tex, TexSampler, p + t * float2(0.034, 0.013), 0.8).r;
float b = Texture2DSampleBias(Tex, TexSampler, p * 0.77 + float2(0.37, 0.61) - t * float2(0.023, 0.017), 0.8).r;
float web = smoothstep(0.05, 0.80, a * 0.8 + b * 0.6);
return float4(lerp(DeepColor, WebColor, web), Strength * lerp(0.55, 1.0, web));
