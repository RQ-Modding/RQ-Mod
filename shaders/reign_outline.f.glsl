/* Copyright (C) 2024 kichikuou <KichikuouChrome@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://gnu.org/licenses/>.
 */

// A mesh cut by alpha in the colour pass is cut the same way here, so its outline's back faces
// stand only behind what is drawn: drawn whole, a hair card's or a leaf's black back faces showed
// through the holes its alpha cuts (RQ MOD 2.89.1).
#define CUT_NONE 0
#define CUT_ALPHA 1      // the colour's alpha, cut at 0.75 (the colour pass's ALPHA_TEST)
#define CUT_ALPHA_MAP 2  // the alpha map's red, cut at 0.1 (its ALPHA_MAP_TEST)

uniform vec3 outline_color;
uniform int alpha_cut;
uniform sampler2D color_texture;
uniform sampler2D alpha_texture;

in vec2 tex_coord;
out vec4 frag_color;

void main() {
	if (alpha_cut == CUT_ALPHA) {
		if (texture(color_texture, tex_coord).a < 0.75)
			discard;
	} else if (alpha_cut == CUT_ALPHA_MAP) {
		if (texture(alpha_texture, tex_coord).r < 0.1)
			discard;
	}
	frag_color = vec4(outline_color, 1.0);
}
