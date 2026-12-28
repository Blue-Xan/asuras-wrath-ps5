float4 wideTap(uint resourceDescriptorIndex, uint samplerDescriptorIndex, float2 texCoord, float2 spacing)
{
	Texture2D<float4> source = g_Texture2DDescriptorHeap[resourceDescriptorIndex];
	const float texels = length(spacing * getTexture2DDimensions(source));
	const int count = texels > 2.5 ? min(int(texels + 0.5), 12) : 1;
	float4 sum = 0.0;
	[loop] for (int i = 0; i < count; ++i)
	{
		sum += tfetch2D(resourceDescriptorIndex, samplerDescriptorIndex, texCoord + spacing * ((i + 0.5) / count - 0.5), float2(0, 0));
	}
	return sum / count;
}

