/* Copyright (C) 2026 RQ_modding
 *
 * FSR 1's first pass, EASU (Edge Adaptive Spatial Upsampling), for the present filter "fsr"
 * (RQ MOD 2.68.0): the game's picture enlarged into a picture at the window's view size, each
 * pixel a Lanczos-like sum of the 12 nearest pixels stretched along the local edge, kept within
 * the 4 nearest pixels' range (no ringing). present_fsr.f.glsl sharpens it (RCAS).
 *
 * A GLSL port of FsrEasuF from AMD FidelityFX Super Resolution 1.0 (ffx_fsr1.h), in 32-bit floats,
 * reading single texels where the original gathers four at once:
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
uniform vec2 tex_size;   // the picture read, in pixels

in vec2 tex_coord;
out vec4 frag_color;

// Not clamped to 0..1: with the 3D at the window's size the picture is a float one, whose bright
// blends over the 3D's white may pass 1 (present_layered.f.glsl needs them as drawn).
vec3 easu_fetch(ivec2 p, ivec2 last)
{
	return texelFetch(tex, clamp(p, ivec2(0), last), 0).rgb;
}

// Luma times 2, as FSR's.
float easu_luma(vec3 c)
{
	return c.b * 0.5 + (c.r * 0.5 + c.g);
}

// One of the four pixels around the point: its bilinear weight w, the direction from the '+'
// around it (a above, b left, c itself, d right, e below), and the edge's length.
void easu_set(inout vec2 dir, inout float len, float w, float la, float lb, float lc, float ld, float le)
{
	float dc = ld - lc;
	float cb = lc - lb;
	float len_x = 1.0 / max(max(abs(dc), abs(cb)), 1.0 / 65536.0);
	float dir_x = ld - lb;
	dir.x += dir_x * w;
	len_x = clamp(abs(dir_x) * len_x, 0.0, 1.0);
	len_x *= len_x;
	len += len_x * w;
	float ec = le - lc;
	float ca = lc - la;
	float len_y = 1.0 / max(max(abs(ec), abs(ca)), 1.0 / 65536.0);
	float dir_y = le - la;
	dir.y += dir_y * w;
	len_y = clamp(abs(dir_y) * len_y, 0.0, 1.0);
	len_y *= len_y;
	len += len_y * w;
}

// One tap of the kernel: its offset turned along the edge, stretched, then FSR's approximation of
// Lanczos 2 within the window lob.
void easu_tap(inout vec3 acc, inout float acc_w, vec2 off, vec2 dir, vec2 len, float lob, float clp, vec3 c)
{
	vec2 v = vec2(off.x * dir.x + off.y * dir.y, off.x * -dir.y + off.y * dir.x);
	v *= len;
	float d2 = min(v.x * v.x + v.y * v.y, clp);
	float wb = 2.0 / 5.0 * d2 - 1.0;
	float wa = lob * d2 - 1.0;
	wb *= wb;
	wa *= wa;
	wb = 25.0 / 16.0 * wb - (25.0 / 16.0 - 1.0);
	float w = wb * wa;
	acc += c * w;
	acc_w += w;
}

void main()
{
	vec2 pp = tex_coord * tex_size - vec2(0.5);
	vec2 fp = floor(pp);
	pp -= fp;
	ivec2 p = ivec2(fp);
	ivec2 last = ivec2(tex_size) - ivec2(1);
	//    b c
	//  e f g h
	//  i j k l
	//    n o
	vec3 b = easu_fetch(p + ivec2(0, -1), last);
	vec3 c = easu_fetch(p + ivec2(1, -1), last);
	vec3 e = easu_fetch(p + ivec2(-1, 0), last);
	vec3 f = easu_fetch(p, last);
	vec3 g = easu_fetch(p + ivec2(1, 0), last);
	vec3 h = easu_fetch(p + ivec2(2, 0), last);
	vec3 i = easu_fetch(p + ivec2(-1, 1), last);
	vec3 j = easu_fetch(p + ivec2(0, 1), last);
	vec3 k = easu_fetch(p + ivec2(1, 1), last);
	vec3 l = easu_fetch(p + ivec2(2, 1), last);
	vec3 n = easu_fetch(p + ivec2(0, 2), last);
	vec3 o = easu_fetch(p + ivec2(1, 2), last);
	float bl = easu_luma(b), cl = easu_luma(c), el = easu_luma(e), fl = easu_luma(f);
	float gl = easu_luma(g), hl = easu_luma(h), il = easu_luma(i), jl = easu_luma(j);
	float kl = easu_luma(k), ll = easu_luma(l), nl = easu_luma(n), ol = easu_luma(o);

	vec2 dir = vec2(0.0);
	float len = 0.0;
	easu_set(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bl, el, fl, gl, jl);
	easu_set(dir, len, pp.x * (1.0 - pp.y), cl, fl, gl, hl, kl);
	easu_set(dir, len, (1.0 - pp.x) * pp.y, fl, il, jl, kl, nl);
	easu_set(dir, len, pp.x * pp.y, gl, jl, kl, ll, ol);

	// The direction normalized (none: along x), the length shaped.
	float dir_r = dot(dir, dir);
	bool zero = dir_r < 1.0 / 32768.0;
	dir_r = zero ? 1.0 : inversesqrt(dir_r);
	dir.x = zero ? 1.0 : dir.x;
	dir *= dir_r;
	len = len * 0.5;
	len *= len;
	// The kernel stretched from 1 along x or y to the square root of 2 on a diagonal, and the window
	// from about 1.4 to a little over 2 with the amount of edge.
	float stretch = dot(dir, dir) / max(abs(dir.x), abs(dir.y));
	vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
	float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
	float clp = 1.0 / lob;

	vec3 min4 = min(min(f, g), min(j, k));
	vec3 max4 = max(max(f, g), max(j, k));
	vec3 acc = vec3(0.0);
	float acc_w = 0.0;
	easu_tap(acc, acc_w, vec2(0.0, -1.0) - pp, dir, len2, lob, clp, b);
	easu_tap(acc, acc_w, vec2(1.0, -1.0) - pp, dir, len2, lob, clp, c);
	easu_tap(acc, acc_w, vec2(-1.0, 1.0) - pp, dir, len2, lob, clp, i);
	easu_tap(acc, acc_w, vec2(0.0, 1.0) - pp, dir, len2, lob, clp, j);
	easu_tap(acc, acc_w, vec2(0.0, 0.0) - pp, dir, len2, lob, clp, f);
	easu_tap(acc, acc_w, vec2(-1.0, 0.0) - pp, dir, len2, lob, clp, e);
	easu_tap(acc, acc_w, vec2(1.0, 1.0) - pp, dir, len2, lob, clp, k);
	easu_tap(acc, acc_w, vec2(2.0, 1.0) - pp, dir, len2, lob, clp, l);
	easu_tap(acc, acc_w, vec2(2.0, 0.0) - pp, dir, len2, lob, clp, h);
	easu_tap(acc, acc_w, vec2(1.0, 0.0) - pp, dir, len2, lob, clp, g);
	easu_tap(acc, acc_w, vec2(1.0, 2.0) - pp, dir, len2, lob, clp, o);
	easu_tap(acc, acc_w, vec2(0.0, 2.0) - pp, dir, len2, lob, clp, n);
	frag_color = vec4(min(max4, max(min4, acc / acc_w)), 1.0);
}
