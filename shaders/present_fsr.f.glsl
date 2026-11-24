/* Copyright (C) 2026 RQ_modding
 *
 * FSR 1's second pass, RCAS (Robust Contrast Adaptive Sharpening), the present filter "fsr" (RQ
 * MOD 2.68.0). It reads the picture present_fsr_easu.f.glsl enlarged to the window's view size, one
 * texel for each pixel drawn, and sharpens each pixel against its four neighbours as far as they
 * allow it without clipping. As a function, so the 3D at the window's size sharpens its two
 * enlarged pictures the same way (present_layered.f.glsl).
 *
 * A GLSL port of FsrRcasF from AMD FidelityFX Super Resolution 1.0 (ffx_fsr1.h), in 32-bit floats,
 * without its denoise option:
 *
 * Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
 * associated documentation files (the "Software"), to deal in the Software without restriction,
 * including without limitation the rights to use, copy, modify, merge, publish, distribute,
 * sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or
 * substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
 * NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 * DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT
 * OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

uniform sampler2D tex;
uniform vec2 tex_size;   // the enlarged picture, in pixels: the window's view

in vec2 tex_coord;
out vec4 frag_color;

// The sharpness: 2 to the power of minus 0.2 stops (0 stops is the most FSR gives).
const float RCAS_SHARPNESS = 0.8705506;
// The most a pixel's neighbours are taken from it (FSR_RCAS_LIMIT).
const float RCAS_LIMIT = 0.25 - 1.0 / 16.0;

// Not clamped to 0..1, as in present_fsr_easu.f.glsl: a pixel past 1 is not sharpened (its limit
// below comes out positive), so it stays as drawn.
vec3 rcas_fetch(sampler2D src, ivec2 p, ivec2 last)
{
	return texelFetch(src, clamp(p, ivec2(0), last), 0).rgb;
}

vec4 present_sample(sampler2D src, vec2 coord)
{
	ivec2 last = ivec2(tex_size) - ivec2(1);
	ivec2 p = clamp(ivec2(coord * tex_size), ivec2(0), last);
	//    b
	//  d e f
	//    h
	vec3 b = rcas_fetch(src, p + ivec2(0, -1), last);
	vec3 d = rcas_fetch(src, p + ivec2(-1, 0), last);
	vec3 e = rcas_fetch(src, p, last);
	vec3 f = rcas_fetch(src, p + ivec2(1, 0), last);
	vec3 h = rcas_fetch(src, p + ivec2(0, 1), last);
	vec3 mn4 = min(min(b, d), min(f, h));
	vec3 mx4 = max(max(b, d), max(f, h));
	// How far the lobe may go before a channel leaves 0 to 1, by the ring's minimum and maximum.
	vec3 hit_min = min(mn4, e) / max(4.0 * mx4, vec3(1.0 / 65536.0));
	vec3 hit_max = (1.0 - max(mx4, e)) / min(4.0 * mn4 - 4.0, vec3(-1.0 / 65536.0));
	vec3 lobe3 = max(-hit_min, hit_max);
	float lobe = max(-RCAS_LIMIT, min(max(lobe3.r, max(lobe3.g, lobe3.b)), 0.0)) * RCAS_SHARPNESS;
	vec3 c = (lobe * (b + d + f + h) + e) / (4.0 * lobe + 1.0);
	return vec4(c, 1.0);
}

#ifndef PRESENT_LAYERED
void main()
{
	frag_color = present_sample(tex, tex_coord);
}
#endif
