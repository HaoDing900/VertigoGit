// Sea water (cyan blood) with a little red blood drifting in it.
// Aspect keeps the caustic cells round on a bar that is ~90x wider than it is tall.
float2 uv = saturate(UV);
float t = T * FlowSpeed + TimeOffset;
float2 p = float2(uv.x * Aspect, uv.y) * CellScale;
p += 0.004 * float2(sin(p.y * 40.0 + t * 0.7), sin(p.x * 23.0 + t * 0.5));

// Caustic web: one clear net, and a second one bent by the first that only adds the sparkle.
float net = Texture2DSampleBias(Tex, TexSampler, p + t * float2(0.0060, 0.0022), -0.7).r;
float net2 = Texture2DSampleBias(Tex, TexSampler, p * 0.83 + float2(0.37, 0.61) - t * float2(0.0045, 0.0013) + (net - 0.5) * Refraction, -0.7).r;
float web = pow(saturate(net), WebContrast);
float spark = pow(saturate(net * (0.35 + net2)), SparkSharpness);

// Same texture far down its mips: soft cyan haze around the net, and slow large blood clouds.
float haze = Texture2DSampleLevel(Tex, TexSampler, p + t * float2(0.0060, 0.0022), 3.0).r;
float cloud = Texture2DSampleLevel(Tex, TexSampler, p * 0.55 + float2(0.13, 0.47) + t * float2(-0.0030, 0.0016), 4.3).r;
float blood = smoothstep(1.0 - BloodAmount, 1.0 - BloodAmount + BloodSoftness, cloud * 4.0);
// Thin red threads inside the clouds, curled by the haze.
float thread = Texture2DSampleLevel(Tex, TexSampler, p * 0.62 + float2(0.71, 0.29) + (haze - 0.3) * 0.07 + t * float2(-0.0040, 0.0020), 1.0).r;
// Mostly a dim stain; only the densest part of a thread glows.
thread = (thread * 0.22 + thread * thread * thread * 0.6) * blood;

float inCell = 1.0 - saturate(web * 1.5);
float3 color = lerp(DeepColor, BloodDarkColor, blood * 0.9);
color += WaterColor * saturate(haze * HazeGain) * (1.0 - 0.55 * blood);
color += BloodColor * thread * BloodGain * inCell;
color += WebColor * web * WebGain;
color += SparkColor * spark * SparkGain;
color *= lerp(1.0, 1.0 - BottomShade, uv.y * uv.y);
return float4(max(color, 0.0), saturate(LiquidOpacity));
