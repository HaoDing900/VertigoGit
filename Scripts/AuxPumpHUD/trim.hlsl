// Thin chrome rim around the charge bar, and the dark track inside it. No texture.
// Size is the drawn box in HUD units, so thickness is in the same units at any resolution.
float2 size = float2(Width, Height);
float2 p = (UV - 0.5) * size;
float R = Height * 0.5 - 1.6;
float2 q = float2(max(abs(p.x) - (Width * 0.5 - 1.6 - R), 0.0), p.y);
float r = length(q);
float d = r - R;                       // 0 on the outer edge, negative inside
float aa = max(fwidth(p.y), 0.001);
float outer = saturate(0.5 - d / aa);
float inner = saturate(0.5 - (d + Thickness) / aa);
float metal = outer * (1.0 - inner);

// Rounded cross-section lit from above: the outer half of the rim faces away from the bar, the inner half into it.
float t = saturate(-d / Thickness);
float facing = -(q.y / max(r, 0.001)) * (1.0 - 2.0 * t);
float shade = smoothstep(0.1, 0.95, 0.5 + 0.5 * facing);
// Uneven reflection along the length, so it reads as polished metal and not a grey line.
shade *= 0.80 + 0.14 * sin(p.x * 0.071 + 0.8) + 0.10 * sin(p.x * 0.19 + 2.1);
float3 color = lerp(DarkColor, LightColor, saturate(shade));

float shadow = 0.45 * saturate(1.0 - d / 1.6);
float back = lerp(shadow, TrackOpacity, inner);
float alpha = metal + (1.0 - metal) * back;
return float4(color * metal / max(alpha, 0.001), alpha);
