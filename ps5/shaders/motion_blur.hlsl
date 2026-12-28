	{
		static const int kSamples = 24;
		static const float kBackgroundLength = 1.0;
		static const float kCharacterLength = 0.3;
		const float2 center = r1.zw;
		const bool character = r2.x + r2.y > 0.0;
		const float2 direction = r9.xy * (character ? kCharacterLength : kBackgroundLength);
		const float first = min(0.0, min(min(r5.x, r5.y), min(r5.z, r5.w)));
		const float last = max(0.0, max(max(r5.x, r5.y), max(r5.z, r5.w)));
		const float amount = saturate(length(direction * C(5).xy));
		float4 sum = float4(r6.xyz, 1.0);
		[branch] if (amount > 0.0)
		{
			[loop] for (int i = 0; i < kSamples; ++i)
			{
				const float2 at = clamp(center + direction * lerp(first, last, (i + 0.5) / kSamples), C(4).xy, C(4).zw);
				const float2 change = tfetch2D(s1_Texture2DDescriptorIndex, s1_SamplerDescriptorIndex, at, float2(0, 0)).xy - r2.xy;
				const float weight = saturate(1.0 - dot(change, change) * c254.w);
				sum += float4(tfetch2D(s2_Texture2DDescriptorIndex, s2_SamplerDescriptorIndex, at, float2(0, 0)).xyz, 1.0) * weight;
			}
		}
		r1.w = r0.w * amount;
		oC0.w = r0.w * (1.0 - r1.w);
		r0.xyz = sum.xyz;
		r1.x = 1.0 / sum.w;
	}
