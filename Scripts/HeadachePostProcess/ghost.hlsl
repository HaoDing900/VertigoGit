// Current-frame spatial ghost: one additional scene-color sample, no history buffer.
float2 uv = GetViewportUV(Parameters);
float2 pixelUV = View.ViewSizeAndInvSize.zw;
float2 shifted = uv + float2(GhostPixels, GhostPixels * 0.12) * pixelUV;
float2 bufferUV = ClampSceneTextureUV(ViewportUVToSceneTextureUV(shifted, 14), 14);
float3 echo = SceneTextureLookup(bufferUV, 14, false).rgb;
float contrast = dot(abs(echo - Base.rgb), float3(0.299, 0.587, 0.114));
float edge = smoothstep(0.025, 0.18, contrast);
// Short, smoothly faded bursts; Time is an unpaused Material Time node.
float phase = frac(Clock * 0.83);
float burst = smoothstep(0.0, 0.025, phase) * (1.0 - smoothstep(0.075, 0.14, phase));
float amount = saturate(Intensity) * saturate(GhostAmount) * edge * burst;
return lerp(Base.rgb, echo, amount);
