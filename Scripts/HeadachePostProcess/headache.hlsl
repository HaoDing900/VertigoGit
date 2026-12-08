// UE 5.3 Post Process / After Tonemapping. Exactly one exposed scalar.
// Base is SceneTexture:PostProcessInput0, so Unreal declares scene-color resources.
float strength = saturate(HeadacheIntensity);
float2 uv = GetViewportUV(Parameters);
float2 pixel = View.ViewSizeAndInvSize.zw;
float2 pos = uv * View.ViewSizeAndInvSize.xy;

// Persistent perceptual double image with slow drift, rather than a rare gated glitch.
float drift = sin(Clock * 0.85);
float2 offset = float2(6.5 + drift * 1.5, 0.8 + drift * 0.5) * strength;
float2 echoUV = ClampSceneTextureUV(ViewportUVToSceneTextureUV(uv + offset * pixel, 14), 14);
float3 echo = SceneTextureLookup(echoUV, 14, false).rgb;
float contrast = dot(abs(echo - Base.rgb), float3(0.299, 0.587, 0.114));
float edge = smoothstep(0.012, 0.14, contrast);
float ghost = strength * (0.32 + 0.06 * drift) * edge;
// Blood-red channel-separated echo, restricted to the existing offset-edge mask.
// Preserve detail in the shifted red channel and suppress green/blue in that echo only.
float echoLuma = dot(echo, float3(0.299, 0.587, 0.114));
float3 bloodEcho = float3(max(echo.r, echoLuma), echo.g * 0.07, echo.b * 0.10);
float3 color = lerp(Base.rgb, bloodEcho, ghost);

// Two spatial scales and rounded, irregular grain clusters. No Noise texture or sin hash.
// Interpolated refresh avoids harsh frame-to-frame luminance snapping.
float frame = Clock * 16.0;
float phase = smoothstep(0.0, 1.0, frac(frame));
float frame0 = floor(frame);
float2 clusterCell = floor(pos / 8.5);
float3 c = frac(float3(clusterCell, frame0) * 0.1031);
c += dot(c, c.yzx + 33.33);
float cluster = frac((c.x + c.y) * c.z);
float2 grainPos = pos / 2.1 + (cluster - 0.5) * float2(1.7, 2.3);
float2 grainCell = floor(grainPos);
float2 inside = frac(grainPos) - 0.5;
float shape = saturate(1.0 - dot(inside, inside) * 2.5);
float3 h0 = frac(float3(grainCell, frame0) * 0.1031);
h0 += dot(h0, h0.yzx + 33.33);
float n0 = frac((h0.x + h0.y) * h0.z);
float3 h1 = frac(float3(grainCell, frame0 + 1.0) * 0.1031);
h1 += dot(h1, h1.yzx + 33.33);
float n1 = frac((h1.x + h1.y) * h1.z);
float noise = (lerp(n0, n1, phase) * 2.0 - 1.0) * shape;
noise = noise * (0.65 + cluster * 0.7) + (cluster - 0.5) * 0.22;
float luma = dot(color, float3(0.299, 0.587, 0.114));
float shadows = 1.0 - smoothstep(0.12, 0.8, luma);
color = max(color + noise * strength * shadows * (0.075 + 0.14 * sqrt(max(luma, 0.0))), 0.0);

// Uneven charcoal pressure: no blood-red damage vignette and no whole-frame desaturation.
float2 p = (uv - 0.5) * 2.0;
float r2 = dot(p, p);
float irregular = 1.0 + 0.16 * p.x - 0.12 * p.y + 0.18 * p.x * p.y;
float rim = smoothstep(0.32 * 0.32, 1.12, r2 * irregular);
float pressure = rim * strength;
float gray = dot(color, float3(0.299, 0.587, 0.114));
color = lerp(color, gray.xxx, pressure * 0.35);
color *= lerp(float3(1.0, 1.0, 1.0), float3(0.20, 0.18, 0.18), pressure * 0.90);
return color;
