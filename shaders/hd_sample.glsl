/* RQ MOD, HD mode (2.72.0): put before every fragment shader gfx_load_shader loads (src/video.c).
 *
 * hd_texture samples a picture as texture() does, unless the HD frame is being drawn (hd_sample
 * set by gfx_prepare_job), where a picture of the game's 1x size is enlarged at its place:
 * 0 the GPU's bilinear, 1 bilinear on the colours weighted by their alpha (no dark fringe where a
 * transparent texel's colour is black), 2 the same in bicubic (Catmull-Rom, its overshoot clamped).
 * At the texels' centres (a picture drawn one texel to one pixel) all three give the texel.
 */
uniform int hd_sample;

vec4 hd_texel(sampler2D t, ivec2 p, ivec2 size)
{
	vec4 c = texelFetch(t, clamp(p, ivec2(0), size - ivec2(1)), 0);
	return vec4(c.rgb * c.a, c.a);
}

vec4 hd_unpremultiply(vec4 c)
{
	c = clamp(c, 0.0, 1.0);
	return c.a > 0.0 ? vec4(min(c.rgb / c.a, vec3(1.0)), c.a) : vec4(0.0);
}

vec4 hd_cubic_weights(float t)
{
	float t2 = t * t, t3 = t2 * t;
	return vec4(-0.5 * t3 + t2 - 0.5 * t,
		1.5 * t3 - 2.5 * t2 + 1.0,
		-1.5 * t3 + 2.0 * t2 + 0.5 * t,
		0.5 * t3 - 0.5 * t2);
}

vec4 hd_texture(sampler2D t, vec2 uv)
{
	if (hd_sample == 0)
		return texture(t, uv);
	ivec2 size = textureSize(t, 0);
	vec2 p = uv * vec2(size) - 0.5;
	vec2 f = fract(p);
	ivec2 i = ivec2(floor(p));
	if (hd_sample == 1) {
		vec4 a = hd_texel(t, i, size);
		vec4 b = hd_texel(t, i + ivec2(1, 0), size);
		vec4 c = hd_texel(t, i + ivec2(0, 1), size);
		vec4 d = hd_texel(t, i + ivec2(1, 1), size);
		return hd_unpremultiply(mix(mix(a, b, f.x), mix(c, d, f.x), f.y));
	}
	vec4 wx = hd_cubic_weights(f.x), wy = hd_cubic_weights(f.y);
	vec4 sum = vec4(0.0);
	for (int y = 0; y < 4; y++) {
		vec4 row = wx.x * hd_texel(t, i + ivec2(-1, y - 1), size)
			+ wx.y * hd_texel(t, i + ivec2(0, y - 1), size)
			+ wx.z * hd_texel(t, i + ivec2(1, y - 1), size)
			+ wx.w * hd_texel(t, i + ivec2(2, y - 1), size);
		sum += row * wy[y];
	}
	sum = clamp(sum, 0.0, 1.0);
	sum.rgb = min(sum.rgb, vec3(sum.a));
	return hd_unpremultiply(sum);
}
