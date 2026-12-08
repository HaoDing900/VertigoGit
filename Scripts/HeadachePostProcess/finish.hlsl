float strength = saturate(Intensity);
float2 uv = GetViewportUV(Parameters);
float2 size = View.ViewSizeAndInvSize.xy;
// Coarse monochrome hash, refreshed at a controlled film-like rate. No Noise texture.
float2 cell = floor(uv * size / max(GrainPixels, 1.0));
float tick = floor(Clock * max(GrainFPS, 1.0));
float3 h = frac(float3(cell.x, cell.y, tick) * 0.1031);
h += dot(h, h.yzx + 33.33);
float noise = frac((h.x + h.y) * h.z) * 2.0 - 1.0;
float luma = dot(Source.rgb, float3(0.299, 0.587, 0.114));
float shadows = 1.0 - smoothstep(0.08, 0.65, luma);
// Small toe lift keeps grain visible in shadows without turning blacks into white snow.
float3 color = max(Source.rgb + noise * GrainAmount * strength * shadows * (0.18 + luma), 0.0);
float2 p = (uv - 0.5) * 2.0;
// Screen-relative ellipse preserves the central reading area at different aspect ratios.
float r2 = dot(p, p);
float irregular = 1.0 + 0.11 * p.x - 0.09 * p.y + 0.13 * p.x * p.y;
float inner = clamp(ClearRadius, 0.2, 0.85);
float mask = smoothstep(inner * inner, 1.55, r2 * irregular);
float breathe = 0.94 + 0.06 * sin(Clock * 1.7);
float pressure = saturate(mask * PressureAmount * strength * breathe);
// Tint is a dark red multiplier: it darkens instead of emitting a red light leak.
color *= lerp(float3(1.0, 1.0, 1.0), saturate(PressureTint.rgb), pressure);
return color;
