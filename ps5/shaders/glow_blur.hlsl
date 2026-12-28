	const float2 tapSpacing = r0.wz - r0.xy;
	r6.xyzw = wideTap(s0_Texture2DDescriptorIndex, s0_SamplerDescriptorIndex, r1.xy, tapSpacing);
	r5.xyzw = wideTap(s0_Texture2DDescriptorIndex, s0_SamplerDescriptorIndex, r0.wz, tapSpacing);
	r4.xyzw = wideTap(s0_Texture2DDescriptorIndex, s0_SamplerDescriptorIndex, r0.xy, tapSpacing);
	r8.xyzw = wideTap(s0_Texture2DDescriptorIndex, s0_SamplerDescriptorIndex, r1.wz, tapSpacing);
	r3.xyzw = wideTap(s0_Texture2DDescriptorIndex, s0_SamplerDescriptorIndex, r2.xy, tapSpacing);
