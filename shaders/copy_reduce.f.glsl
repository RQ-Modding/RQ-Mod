/* RQ MOD (2.91.7): a picture made smaller, as the game's own DrawGraph.CopyReduce makes it.
 *
 * Each pixel is the mean of every source texel under it, each weighed by how much of it the pixel
 * covers. Sampling the source once a pixel, as a stretched copy does, reads four texels wherever
 * the pixel covers more: of a face of 196 by 232 drawn at 24 by 29, nine in ten were never read.
 *
 * The sums are whole numbers, in units of 1/dst_rect.zw of a texel, and the division drops the
 * fraction, as the game's does, so the result is the game's to the bit. The colour is not weighed
 * by the alpha, which the game reduces apart (CopyReduceAMap).
 */

uniform sampler2D tex;
uniform ivec4 src_rect; // x, y, w, h in the source's texels
uniform ivec4 dst_rect; // x, y, w, h in the destination's pixels

out vec4 frag_color;

void main() {
	ivec2 last = textureSize(tex, 0) - 1;
	ivec2 lo = (ivec2(gl_FragCoord.xy) - dst_rect.xy) * src_rect.zw;
	ivec2 hi = lo + src_rect.zw;
	ivec2 from = lo / dst_rect.zw;
	ivec2 to = (hi - 1) / dst_rect.zw;
	uvec4 sum = uvec4(0u);
	for (int y = from.y; y <= to.y; y++) {
		int wy = min(hi.y, (y + 1) * dst_rect.w) - max(lo.y, y * dst_rect.w);
		for (int x = from.x; x <= to.x; x++) {
			int wx = min(hi.x, (x + 1) * dst_rect.z) - max(lo.x, x * dst_rect.z);
			vec4 c = texelFetch(tex, clamp(src_rect.xy + ivec2(x, y), ivec2(0), last), 0);
			sum += uvec4(c * 255.0 + 0.5) * uint(wx * wy);
		}
	}
	frag_color = vec4(sum / uint(src_rect.z * src_rect.w)) / 255.0;
}
