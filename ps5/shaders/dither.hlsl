	{
		const float2 pixel = floor(iPos.xy);
		const float3 noise = frac(52.9829189 * frac(0.06711056 * (pixel.x + float3(0.0, 47.0, 95.0)) + 0.00583715 * (pixel.y + float3(0.0, 17.0, 34.0))));
		oC0.xyz += (noise - 0.5) * (0.998 / 255.0);
	}
