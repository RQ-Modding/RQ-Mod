/* In-engine Lua mods (meson -Dmodloader=true). No RVA inject. */

#ifndef RQ_MODLOADER_H
#define RQ_MODLOADER_H

#include <stdbool.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <setjmp.h>

struct ain;
struct lua_State;
struct cg;
struct cg_metrics;
struct sprite;

#ifdef RQ_MODLOADER

void rq_mods_early_init(void);
void rq_mods_init(struct ain *ain);
void rq_mods_on_vm_call(int fno, int struct_page);
/* The crossings between Lua and the game, so the title can close Lua first (modloader_unwind.c). */
int rq_lua_pcall(struct lua_State *L, int nargs, int nresults, int msgh);
bool rq_resetting(void);
extern const char *const rq_title_error;
int rq_cross_vm_enter(void);
jmp_buf *rq_cross_jb(int at);
void rq_cross_vm_leave(int at);
_Noreturn void rq_cross_raise(void);
void rq_cross_reset(void);
void rq_unwind_install(struct lua_State *L);
/* After the title's reset: state the reset left half way, as a call it never ended. */
void rq_scene_after_reset(void);
void rq_hud_after_reset(void);
int rq_hud_menu_open(void);
void rq_events_after_reset(void);
#ifdef lua_pcall
#undef lua_pcall
#define lua_pcall(L, n, r, f) rq_lua_pcall((L), (n), (r), (f))
#endif
void rq_crash_note_log(const char *line);
void rq_crash_note_call(int fno, int struct_page);
void rq_crash_crumb(const char *what, int a, int b);
void rq_crash_vm_error(const char *msg);
void rq_crash_test(void);
/* Samples the game thread's stack (from another thread) into logs\rqmod-where-*.txt. */
int rq_crash_where(char *out, size_t n);
void rq_crash_rotate_logs(const char *dir);
void rq_crash_install(void);
bool rq_mods_swallow_msgbox(const char *title, const char *msg);
void rq_mods_agent_start(void);
void rq_log(const char *fmt, ...);
const char *rq_build_stamp(void);
void rq_format_sp_now(char *buf, size_t n);
void rq_window_title(char *buf, size_t n, const char *game_utf);
int rq_chest_install(struct ain *ain);
int rq_lua_chest_on_attempt(struct lua_State *L);
int rq_lua_chest_on_result(struct lua_State *L);
int rq_lua_chest_get(struct lua_State *L);
int rq_lua_chest_set(struct lua_State *L);
int rq_chest_syscall(int code);
int rq_orb_install(struct ain *ain);
int rq_orb_syscall(int code);
int rq_lua_orb_on_heal(struct lua_State *L);
int rq_lua_orb_roster(struct lua_State *L);
int rq_lua_orb_get_state(struct lua_State *L);
int rq_lua_orb_set_state(struct lua_State *L);
int rq_lua_orb_set_status(struct lua_State *L);
int rq_lua_orb_get_hp(struct lua_State *L);
int rq_lua_orb_get_max_hp(struct lua_State *L);
int rq_lua_orb_set_hp(struct lua_State *L);
int rq_lua_orb_full_heal(struct lua_State *L);
int rq_skill_install(struct ain *ain);
int rq_skill_syscall(int code);
int rq_lua_skill_on_describe(struct lua_State *L);
int rq_lua_skill_get(struct lua_State *L);
/* Mod-folder images served as game CGs (modloader_image.c). */
/* rq.debug.stats' pictures (2.71.0): how many, the kept copies' bytes, drops, decodes. */
void rq_image_stats(int *count, size_t *bytes, unsigned long *drops, unsigned long *decodes);
/* hll/PassRegister.c: a text taken out of a register (rq.cgmode.lock, 2.82.0). */
bool rq_passregister_forget_text(int handle, const char *utf8);
bool rq_image_has(int id);
struct cg *rq_image_load(int id);
bool rq_image_metrics(int id, struct cg_metrics *out);
void rq_image_resolve_fields(struct lua_State *L, int t);
/* HD mode (2.72.0): a mod picture given at twice its size (scale = 2) is served halved; these
 * are the 2x pixels of the w by h pixels px being uploaded, when they are such a picture's, else
 * NULL. has_big: some picture or Flash bitmap at 2x was served. */
bool rq_image_has_big(void);
const void *rq_image_big_for(const void *px, int w, int h);
void rq_image_redirect(int game_id, int custom_id);
int rq_lua_image_add(struct lua_State *L);
int rq_lua_image_replace(struct lua_State *L);
int rq_lua_image_restore(struct lua_State *L);
int rq_lua_image_info(struct lua_State *L);
int rq_lua_image_compose(struct lua_State *L);
/* Bitmaps inside the game's Flash files (modloader_image.c, 2.25.0). */
int rq_lua_image_flash_bitmap(struct lua_State *L);
int rq_lua_image_flash_bitmaps(struct lua_State *L);
/* A mod's pictures on the game's 3D textures (modloader_texture.c, 2.64.0). */
int rq_lua_image_texture(struct lua_State *L);
int rq_lua_image_textures(struct lua_State *L);
/* textures_stage and textures_commit for lua/monster.lua, set in the private table at priv. */
void rq_texture_private(struct lua_State *L, int priv);
/* Data\ReignData.red, the game's 3D archive, opened at its first use and kept; NULL when it cannot
 * be opened. */
struct archive;
struct archive *rq_reign_archive(void);
/* Whether the model numbered `own` has a picture of its own for the texture `name` of `folder`
 * (both in the archive's terms: Shift-JIS, ASCII upper case, backslashes). */
bool rq_texture_has_own(int own, const char *folder, const char *name);
/* hll/ReignEngine.c: a texture of `folder` changed (name NULL: every texture of the model numbered
 * own). Each plugin loads the models it keeps from there again, at their next load with no copy on
 * screen. */
void rq_reign_texture_changed(const char *folder, const char *name, int own);
typedef void (*rq_flash_bitmap_fn)(void *ctx, int id, int w, int h, const uint8_t *rgba, int mod, int used);
int rq_flash_bitmaps_each(const char *name_utf8, rq_flash_bitmap_fn fn, void *ctx);
/* Text in the HUD font as straight-alpha RGBA (modloader_hud.c). Main thread. */
/* Text in the game's own font (modloader_gametext.c, 2.5.0). */
struct rq_gametext {
	int face, size, r, g, b, weight;
	int edge, er, eg, eb;  /* edge: outline width in pixels, 0 for none */
	int space;             /* the game's fixed spacing (SetFixedWidthSpacing) */
	float spacing;         /* the game's letter spacing (SetSpacing) */
};
struct texture;
int rq_gametext_available(void);
struct texture *rq_gametext_texture(const char *utf8, const struct rq_gametext *st);
int rq_gametext_measure(const char *utf8, const struct rq_gametext *st, int *w, int *h);
int rq_gametext_measure_game(const char *utf8, const struct rq_gametext *st);
unsigned char *rq_gametext_rgba(const char *utf8, const struct rq_gametext *st, int *w, int *h);
int rq_gametext_center_y(const struct rq_gametext *st, int box_h, int line_h);
void rq_gametext_after_draw(void);
struct lua_State;
/* Reads a text style's font = "game" fields (modloader_hud.c); 0 for the HUD font. */
int rq_hud_game_style(struct lua_State *L, int idx, struct rq_gametext *gt, int *has_shadow,
		      int *dx, int *dy, int *sr, int *sg, int *sb, int *sa);
unsigned char *rq_hud_text_rgba(const char *utf8, float size, int r, int g, int b, int edge,
				int bold, int *w, int *h, int *text_w);
/* The same text drawn into t, which keeps it (rq.sprite's text): HD mode's text at twice its size
 * stays with the texture. false when the text cannot be converted. */
int rq_hud_text_texture(struct texture *t, const char *utf8, float size, int r, int g, int b, int edge,
			int bold, int *text_w);
int rq_lua_image_add_gif(struct lua_State *L);
int rq_lua_image_remove_gif(struct lua_State *L);
int rq_lua_image_gif_info(struct lua_State *L);

/* GIFs served as Flash files (modloader_anim.c). */
int rq_anim_find(const char *name, uint8_t **data, size_t *size);
void rq_anim_full_name(const char *key, char *out, size_t n);
int rq_battle_mark_file(const char *file);
void rq_battle_forget(void);
void rq_state_forget(void);
void rq_states_forget(void);
int rq_states_second_marks(int iic, int out[3]);
int rq_states_syscall(int code);
void rq_battle_marks_changed(void);
void rq_battle_recheck_card(int iic);
int rq_anim_handle(const char *key);
void rq_anim_redirect(int handle);
int rq_anim_of_cg(int no);
void rq_anim_cg_changed(int no);
/* Called with each GIF frame painted on the whole canvas (ARGB, alpha 0 or 255) and its
 * delay in hundredths of a second as the file gives it. Returns an error or NULL. */
typedef const char *(*gif_frame_fn)(void *ctx, const uint8_t *argb, int w, int h, int delay_cs);
const char *rq_gif_frames(const char *path, gif_frame_fn frame, void *ctx, int *w, int *h, int *count);
int rq_anim_source(const char *key, char *path, size_t n);
int rq_sandbox_resolve(struct lua_State *L, const char *rel, char *out, int n);
int rq_lua_skill_define(struct lua_State *L);
int rq_lua_skill_stand_in(struct lua_State *L);
int rq_lua_skills_defined(struct lua_State *L);
int rq_lua_skill_patch(struct lua_State *L);
int rq_events_install(struct ain *ain);
int rq_events_syscall(int code);
/* Scenes: rq.ain.call, rq.ain.hook, rq.scene (modloader_scene.c). */
extern int g_rq_scene_ret_on;
int rq_scene_syscall(int code);
void rq_scene_on_return(int fno);
void rq_scene_open(struct lua_State *L, int rq_index);
void rq_battle_lua_open(struct lua_State *L, int rq_index);
/* The loader's private table, shared by its own Lua parts (2.36.0); never given to a mod. */
void rq_private_push(struct lua_State *L);
/* rq.music (modloader_music.c, lua/music.lua, loader 2.4.0). */
struct channel;
struct channel *rq_music_open(int id, int no);
bool rq_music_added(int no);
void rq_music_open_lua(struct lua_State *L, int rq_index);
void rq_item_open_lua(struct lua_State *L, int rq_index);
void rq_uikit_open(struct lua_State *L, int rq_index);
/* rq.ids: the game's numbers by name (modloader_ids.c, lua/ids.lua). */
void rq_ids_open(struct lua_State *L, int rq_index);
int rq_lua_battle_on_start(struct lua_State *L);
int rq_lua_battle_on_start_first(struct lua_State *L);
/* priv.on_end_first (2.40.0): an on_end callback before every other, for the monsters' drops. */
int rq_lua_battle_on_end_first(struct lua_State *L);
int rq_lua_battle_on_end(struct lua_State *L);
int rq_lua_battle_on_down(struct lua_State *L);
int rq_lua_battle_on_support(struct lua_State *L);
int rq_lua_battle_on_switch(struct lua_State *L);
int rq_lua_battle_set_flame(struct lua_State *L);
int rq_lua_battle_install_flame(struct lua_State *L);
void rq_battle_flames_clear(void);
void rq_battle_marks_live(int on);
int rq_battle_card_sprite(int no);
int rq_battle_chara_card(int iic);
int rq_battle_live(void);
int rq_battle_face_sprite(int no);
int rq_battle_card_iic(int no);
struct sact_sprite;
int rq_face_render(struct sact_sprite *ss);
/* Moving pictures on game CGs (rq.image, 2.25.0): the frames, fitted to the CG's size. */
struct texture;
int rq_moving_begin(int cg, int w, int h, double fps, int real, const char **err);
const char *rq_moving_frame(int cg, const uint8_t *rgba, int delay_ms);
void rq_moving_end(int cg, int ok);
void rq_moving_drop(int cg);
int rq_moving_has(int cg);
int rq_moving_info(int cg, int *frames, int *ms, int *drawn);
int rq_moving_render(struct sact_sprite *ss);
struct texture *rq_moving_part_frame(int cg, int w, int h);
void rq_moving_tag(int spno, int cg);
int rq_image_syscall(int code);
/* Pictures inside the game's Flash files (rq.image.flash_bitmap, 2.25.0); from_mod: the file is
 * a mod's own (2.63.0), which takes only the pictures given for it. */
struct swf;
void rq_flash_swap(const char *name, struct swf *swf, int from_mod);
/* A mod's Flash files (modloader_anim.c, 2.63.0): rq.image.add_flash, remove_flash, flash_info. */
int rq_lua_image_add_flash(struct lua_State *L);
int rq_lua_image_remove_flash(struct lua_State *L);
int rq_lua_image_flash_info(struct lua_State *L);
/* An add_flash file by its full name, as the registry holds it (FWS); 0 when there is none. */
int rq_anim_added_flash(const char *name, uint8_t **data, size_t *size);
/* A Flash file as the game reads it, a mod's before the archive's (parts/flash.c, 2.63.0). */
struct swf *rq_flash_read(const char *name, int *from_mod);
/* A Flash file on an rq.sprite (parts/flash.c and parts/render.c, 2.63.0). */
struct parts_flash;
struct parts_flash *rq_flash_open(const char *name, int *w, int *h, uint64_t *pixels);
void rq_flash_close(struct parts_flash *f);
int rq_flash_frames(const struct parts_flash *f);
int rq_flash_frame(const struct parts_flash *f);
int rq_flash_ended(const struct parts_flash *f);
int rq_flash_goto(struct parts_flash *f, int frame);
int rq_flash_next(struct parts_flash *f);
void rq_flash_mute(struct parts_flash *f, int mute);
void rq_flash_render(struct parts_flash *f, const float m[6], float alpha, const float add[3],
		     const float mult[3], int additive);
int rq_ui_cmd_flashdump(const char *args, char **json_out, char *err, int errsz);
/* rqmod-ctl playscene MOD FILE [FROM] [name=value ...] | stop | status (2.60.0),
 * scenefunctions MOD (2.61.0) and playroom MOD FILE [X,Z[,F]] | stop | status (2.75.0): cmd and its
 * words, answered by the game thread. */
int rq_scene_cmd(const char *cmd, const char *args, char **out, char *err, int errsz);
/* rq.pad (2.84.0): pushes its table; rqmod-ctl pad's words (modloader_pad.c). */
void rq_pad_lua(struct lua_State *L);
void rq_pad_tick(struct lua_State *L);
int rq_pad_cmd(char *args, int paused, char **out, char *err, int errsz);
int rq_lua_battle_set_face(struct lua_State *L);
int rq_lua_battle_get_face(struct lua_State *L);
int rq_lua_battle_on_hp(struct lua_State *L);
void rq_battle_marks_tick(void);
int rq_battle_marks_install(struct ain *a);
int rq_lua_battle_set_buff(struct lua_State *L);
int rq_lua_battle_set_rank_buff(struct lua_State *L);
int rq_lua_battle_set_mark(struct lua_State *L);
int rq_lua_battle_install_states(struct lua_State *L);
void rq_speed_tick(void);
int rq_lua_speed_set(struct lua_State *L);
int rq_lua_speed_get(struct lua_State *L);
void rq_sound_tick(void);
int rq_lua_sound_play(struct lua_State *L);
int rq_lua_sound_play_flash(struct lua_State *L);
int rq_lua_sound_flash_info(struct lua_State *L);
void rq_sound_flash_changed(const char *name);
int rq_lua_sound_stop(struct lua_State *L);
int rq_lua_sound_playing(struct lua_State *L);
int rq_lua_sound_set_volume(struct lua_State *L);
/* 2.78.0: rq.sound.add. A mod's sound file given a number from RQ_SOUND_FIRST, which audio.c's
 * wav_exists and wav_prepare take as the game's own sounds; priv.sound_exists for lua/beeps.lua. */
#define RQ_SOUND_FIRST 900000
int rq_lua_sound_add(struct lua_State *L);
bool rq_sound_added(int no);
struct channel *rq_sound_open(int no);
/* 2.82.0: the mixer an added sound plays on (rq.sound.add's mixer), 0 for no added number. */
int rq_sound_group(int no);
void rq_sound_private(struct lua_State *L, int priv);
void rq_texts_private(struct lua_State *L, int priv);
/* 2.90.0: the texts walk's lines and places for language packs (modloader_texts.c), each the
 * game's (0), a pack's (1) or a mod's (2), a place not shown -1; the strings the game holds where
 * the walk sees them shown, each given to a map that answers its new string or NULL. */
struct string;
typedef struct string *(*rq_texts_map_fn)(const struct string *s, void *ctx);
void rq_texts_walk(void);
int rq_texts_walk_ms(void);
int rq_texts_line_fn(int i);
const struct string *rq_texts_line_orig(int i);
int rq_texts_line_state(int i);
void rq_texts_line_set(int i, struct string *s);
int rq_texts_places(void);
int32_t rq_texts_place_orig(int i);
int rq_texts_place_state(int i);
void rq_texts_place_set(int i, int32_t str);
int32_t rq_texts_add_string(struct string *s);
int rq_texts_remap(rq_texts_map_fn map, void *ctx, int *seen);
/* 2.90.0: language packs (modloader_lang.c): rq.lang's private calls, the chosen language applied
 * after the mods loaded, the language WindowSetting.json keeps (hll/SystemService.c). */
void rq_lang_private(struct lua_State *L, int priv);
void rq_lang_start(void);
void rq_missing_skills_start(struct lua_State *L);
const char *rq_window_language(void);
void rq_set_window_language(const char *code);
int rq_lua_battle_states(struct lua_State *L);
int rq_lua_battle_set_state(struct lua_State *L);
int rq_lua_battle_buffs(struct lua_State *L);
void rq_battle_marks_reload(void);
int rq_lua_quests_on_clear(struct lua_State *L);
int rq_lua_quests_state(struct lua_State *L);
int rq_lua_quests_set_state(struct lua_State *L);
int rq_lua_quests_unlock(struct lua_State *L);
/* Items: define, give, edit, transform (modloader_item.c). */
int rq_item_install(struct ain *ain);
int rq_item_syscall(int code);
int rq_lua_item_define(struct lua_State *L);
int rq_lua_item_edit(struct lua_State *L);
int rq_lua_item_number(struct lua_State *L);
int rq_lua_item_no(struct lua_State *L);
int rq_lua_item_id_of(struct lua_State *L);
int rq_lua_item_get(struct lua_State *L);
int rq_lua_item_find(struct lua_State *L);
int rq_lua_item_count(struct lua_State *L);
int rq_lua_item_set(struct lua_State *L);
int rq_lua_item_give(struct lua_State *L);
int rq_lua_item_transform(struct lua_State *L);
int rq_lua_item_equipped(struct lua_State *L);
int rq_lua_item_remove(struct lua_State *L);
int rq_lua_item_equip(struct lua_State *L);
int rq_lua_item_on_create(struct lua_State *L);
int rq_item_no_from_lua(struct lua_State *L, int idx);
void rq_item_mark_stale(void);
void rq_item_refresh(void);
int rq_item_is_gear_key(const char *key);
void rq_item_check_gear(struct lua_State *L, int t);
void rq_item_give_gear(struct lua_State *L, int t, int iic);
int rq_image_placeholder(void);
/* The Discord icon the title screen's link shows, built into the exe (2.59.2). */
int rq_image_discord(void);
int rq_lua_shop_on_buy(struct lua_State *L);
int rq_lua_loot_add(struct lua_State *L);
int rq_lua_loot_remove(struct lua_State *L);
int rq_lua_loot_on_pick(struct lua_State *L);
int rq_lua_battle_get_drop(struct lua_State *L);
int rq_lua_battle_set_drop(struct lua_State *L);
int rq_lua_quests_on_end(struct lua_State *L);
int rq_lua_dungeon_on_map(struct lua_State *L);
int rq_lua_quests_debug_clear(struct lua_State *L);
int rq_lua_quests_new_this_run(struct lua_State *L);
int rq_lua_skill_sort_as(struct lua_State *L);
int rq_chara_install(struct ain *ain);
int rq_chara_syscall(int code);
int rq_chara_exists(int iic);
int rq_chara_member(int iic, const char *utf, int fallback);
int rq_chara_hp(int iic, int *hp, int *max);
int rq_item_known(int no);
int rq_lua_chara_grant(struct lua_State *L);
int rq_lua_chara_rank(struct lua_State *L);
int rq_lua_chara_slots(struct lua_State *L);
int rq_lua_chara_set_slot(struct lua_State *L);
int rq_lua_chara_set_flavor(struct lua_State *L);
int rq_lua_chara_weapon_detail(struct lua_State *L);
int rq_lua_chara_apply_mod(struct lua_State *L);
int rq_lua_chara_on_recalc(struct lua_State *L);
int rq_lua_chara_on_offer(struct lua_State *L);
int rq_lua_chara_offers(struct lua_State *L);
int rq_lua_chara_set_offer(struct lua_State *L);
int rq_lua_chara_max_uses(struct lua_State *L);
int rq_lua_chara_set_uses(struct lua_State *L);
int rq_lua_chara_set_bar(struct lua_State *L);
int rq_lua_chara_clear_slot(struct lua_State *L);
/* Character roster: define / recruit / edit / forget (modloader_roster.c). */
int rq_roster_install(struct ain *ain);
int rq_roster_syscall(int code);
void rq_roster_apply(int iic);
void rq_roster_mark_stale(void);
void rq_roster_refresh(void);
int rq_lua_chara_define(struct lua_State *L);
int rq_lua_chara_recruit(struct lua_State *L);
int rq_lua_chara_find(struct lua_State *L);
int rq_lua_chara_is_recruited(struct lua_State *L);
int rq_lua_chara_dismiss(struct lua_State *L);
int rq_lua_chara_recalc(struct lua_State *L);
int rq_lua_chara_number(struct lua_State *L);
int rq_lua_chara_no(struct lua_State *L);
int rq_lua_chara_id_of(struct lua_State *L);
int rq_lua_chara_edit(struct lua_State *L);
int rq_lua_chara_get(struct lua_State *L);
int rq_lua_chara_set(struct lua_State *L);
int rq_lua_chara_skill_points(struct lua_State *L);
int rq_lua_chara_add_skill_points(struct lua_State *L);
int rq_lua_chara_forget(struct lua_State *L);
int rq_lua_chara_on_create(struct lua_State *L);
int rq_lua_chara_on_forget(struct lua_State *L);
/* priv.forget_quiet(on) and priv.keep(paths, fn, ...) (2.45.0): the loader's own Lua tries the game's
 * code on a character and puts it back (lua/skills.lua). */
int rq_lua_forget_quiet(struct lua_State *L);
int rq_lua_keep(struct lua_State *L);
int rq_lua_store_get(struct lua_State *L);
int rq_lua_store_set(struct lua_State *L);
int rq_lua_store_delete(struct lua_State *L);
int rq_lua_store_keys(struct lua_State *L);
/* as_mod(id, fn, ...): the stores and rq.savedata keyed by mod id, for the loader's own Lua (2.35.0). */
int rq_lua_as_mod(struct lua_State *L);
int rq_lua_agent_widgets(struct lua_State *L);
void rq_store_push_global(struct lua_State *L);
int rq_lua_combat_on_physical(struct lua_State *L);
int rq_lua_combat_on_accuracy(struct lua_State *L);
int rq_lua_combat_on_crit(struct lua_State *L);
int rq_counter_install(struct ain *ain);
int rq_counter_syscall(int code);
int rq_lua_counter_on_guard_counter(struct lua_State *L);
int rq_battle_install(struct ain *ain);
int rq_battle_syscall(int code);
int rq_lua_battle_on_select_key(struct lua_State *L);
int rq_lua_battle_in_ally_select(struct lua_State *L);
int rq_lua_battle_actor(struct lua_State *L);
int rq_lua_battle_skill_usable(struct lua_State *L);
int rq_shop_install(struct ain *ain);
int rq_shop_syscall(int code);
int rq_lua_shop_on_stock(struct lua_State *L);
int rq_lua_shop_in_stock(struct lua_State *L);
int rq_lua_shop_stock(struct lua_State *L);
int rq_loot_install(struct ain *ain);
int rq_loot_syscall(int code);
int rq_loot_list(struct lua_State *L);
int rq_hud_syscall(int code);
int rq_hud_install(struct ain *ain);
void rq_discord_init(struct ain *ain);
void rq_discord_tick(void);
int rq_discord_enabled(void);
void rq_discord_set_enabled(int on);
int rq_hud_tick(void);
void rq_hud_draw(void);
int rq_hud_block_mouse(void);
int rq_hud_block_keys(void);
int rq_hud_key_blocked(int code);
int rq_hud_capture_mouse(void);
int rq_hud_captured(void);
/* The game's choice menu shows (T_Select::open runs): the HUD is drawn under it (2.7.0). */
int rq_hud_choosing(void);
/* The menu's z, under which the HUD is drawn while it shows: 9991, the game's, or above Config's
 * screen while the menu shows over Config (2.28.0, set by dialog.lua). */
#define RQ_HUD_UNDER_Z 9991
int rq_hud_under_z(void);

/* Save profiles (rq.saves.*). rq_saves_init may replace *save_dir. */
void rq_saves_wait_parent(void);
void rq_saves_init(char **save_dir);
/* The Mods tab in Config (modloader_config.c). */
void rq_config_init(struct ain *ain);
int rq_config_syscall(int code);
int rq_config_mods_page(void);
void rq_config_open(struct lua_State *L, int rq_index);
/* rq.sprite (modloader_sprite.c): mod sprites in the scene list. */
void rq_sprite_open(struct lua_State *L, int rq_index);
void rq_sprite_hooks(struct lua_State *L, int rq_index);
int rq_sprite_tick(void);
/* Before each frame the scene draws (2.69.0). */
void rq_sprite_frame_begin(void);
/* 2.87.0: the sprite is one of the mods' (rq.sprite): drawn through the whole wide frame. */
bool rq_sprite_is_mod(struct sprite *sp);
/* 2.87.0: a game sprite's number a mod names in rq.ui.set_wide's stretch. */
bool rq_wide_stretched(int no);
/* 2.88.0: a game sprite's number a mod names in rq.ui.set_wide's free. */
bool rq_wide_free(int no);
int rq_lua_ui_set_wide(struct lua_State *L);
int rq_lua_ui_wide(struct lua_State *L);
void rq_sprite_cg_changed(int no);
char *rq_sprite_scene_json(void);
/* The base profile's save folder, the same for every profile (NULL before init). */
const char *rq_saves_base_dir(void);
int rq_saves_install(struct ain *ain);
int rq_saves_title_active(void);
int rq_saves_syscall(int code);
void rq_saves_on_game_save(const char *filename);
/* After the game read or deleted a save file (savedata.c); slot files go to rq.savedata. */
void rq_saves_on_game_load(const char *filename);
void rq_saves_on_game_delete(const char *filename);
/* rq.savedata (modloader_roster.c, loader 2.34.0): kept beside the game's slot files. */
void rq_savedata_open(struct lua_State *L, int rq_index);
void rq_savedata_write(const char *slot_file);
void rq_savedata_read(const char *slot_file);
void rq_savedata_remove(const char *slot_file);
int rq_mod_count(void);
const char *rq_mod_id(int i);
const char *rq_mod_dir(int i);
int rq_lua_saves_list(struct lua_State *L);
int rq_lua_saves_active(struct lua_State *L);
int rq_lua_saves_title(struct lua_State *L);
int rq_lua_saves_current_mods(struct lua_State *L);
int rq_lua_saves_vanilla(struct lua_State *L);
int rq_lua_saves_create(struct lua_State *L);
int rq_lua_saves_clone(struct lua_State *L);
int rq_lua_saves_import_vanilla(struct lua_State *L);
int rq_lua_saves_rename(struct lua_State *L);
int rq_lua_saves_delete(struct lua_State *L);
int rq_lua_saves_switch(struct lua_State *L);
int rq_lua_saves_faces(struct lua_State *L);
int rq_lua_saves_import_faces(struct lua_State *L);
int rq_lua_saves_open_folder(struct lua_State *L);
int rq_lua_hud_text_begin(struct lua_State *L);
int rq_lua_hud_text_value(struct lua_State *L);
int rq_lua_hud_text_end(struct lua_State *L);
int rq_lua_input_type(struct lua_State *L);
/* The HUD's text input (2.29.0): whether it is on, and text from rqmod-ctl type (any thread). */
int rq_hud_text_on(void);
void rq_hud_text_queue(const char *utf8);
int rq_lua_hud_block_keys(struct lua_State *L);
int rq_dungeon_active(void);
int rq_dungeon_exploring(void);
void rq_hud_bind_lua(struct lua_State *L);
struct lua_State *rq_lua(void);

int rq_lua_on_frame(struct lua_State *L);
int rq_lua_dungeon_active(struct lua_State *L);
int rq_lua_dungeon_exploring(struct lua_State *L);
int rq_lua_input_mouse(struct lua_State *L);
int rq_lua_input_key(struct lua_State *L);
int rq_lua_input_code(struct lua_State *L);
int rq_lua_input_set_key(struct lua_State *L);
int rq_lua_input_set_mouse(struct lua_State *L);
int rq_lua_input_wheel(struct lua_State *L);
int rq_lua_input_release(struct lua_State *L);
int rq_lua_ui_get(struct lua_State *L);
int rq_lua_ui_aim(struct lua_State *L);
int rq_lua_dungeon_grid(struct lua_State *L);
int rq_lua_ui_shot(struct lua_State *L);
int rq_lua_ui_shot_result(struct lua_State *L);
int rq_lua_ui_window(struct lua_State *L);
int rq_lua_ui_set_window_size(struct lua_State *L);
int rq_lua_ui_set_window_name(struct lua_State *L);
int rq_lua_hud_rect(struct lua_State *L);
int rq_lua_hud_text(struct lua_State *L);
int rq_lua_hud_cg(struct lua_State *L);
int rq_lua_hud_cg_size(struct lua_State *L);
int rq_lua_input_scroll(struct lua_State *L);
int rq_lua_hud_clip(struct lua_State *L);
int rq_lua_hud_clip_push(struct lua_State *L);
int rq_lua_hud_clip_pop(struct lua_State *L);
int rq_lua_hud_top(struct lua_State *L);
int rq_lua_hud_hit(struct lua_State *L);
int rq_lua_hud_clicked(struct lua_State *L);
int rq_lua_hud_block(struct lua_State *L);
int rq_lua_hud_capture_mouse(struct lua_State *L);
int rq_lua_hud_captured(struct lua_State *L);
int rq_lua_ui_choosing(struct lua_State *L);
int rq_lua_hud_set_under_z(struct lua_State *L);
/* The main menu's version banner: x, y, w, h while the title waits for a choice, else nil (2.59.2). */
int rq_lua_title_banner(struct lua_State *L);
/* A choice-menu row's comment as lines the game never cuts (2.45.1, modloader_scene.c). */
int rq_lua_menu_comment(struct lua_State *L);
int rq_lua_ain_patch_local_int(struct lua_State *L);
int rq_lua_ain_patch_imm(struct lua_State *L);
int rq_lua_ain_patch_call_local(struct lua_State *L);
/* modloader_scene.c: where rq.ain.hook's stubs jump, for the code patches (2.34.0). */
int rq_hook_codes(const uint32_t **out);
/* Where the game's own code of a function starts, past rq.ain.hook's stubs and the loader's
 * wrappers, and in *end where it ends (modloader.c). What an install scans or patches: a mod may
 * have hooked the function before the install is first asked for (2.91.5). */
uint32_t rq_game_code(struct ain *ain, int fno, uint32_t *end);
int rq_lua_hud_screen(struct lua_State *L);
int rq_lua_hud_text_width(struct lua_State *L);
int rq_lua_hud_wrap(struct lua_State *L);
int rq_lua_loot_list(struct lua_State *L);

#define RQ_DEBUG_ACTIONS 32
#define RQ_DEBUG_OV 8

struct rq_debug_row {
	char id[40];
	char key[16];
	char label[96];
	char page[24];
	int on;
};

struct rq_debug_view {
	int menu;
	int stats;
	int nactions;
	struct rq_debug_row actions[RQ_DEBUG_ACTIONS];
	double fps;
	double memory_mb;
	double avg_fps;
	int vpf;
	/* 2.69.0: frame and CPU times, the GPU and the monitor. */
	double frame_ms;
	double worst_ms;
	double swap_ms;
	double cpu;
	double updates;
	char gpu[96];
	char monitor[64];
	char shown_by[96];
	int refresh;
	int copied;
	int vsync;
	/* 2.72.0: HD mode shown, its second pass's time, its textures with text at 2x. */
	int hd;
	double hd_ms;
	int hd_texts;
	double hd_text_mb;
	/* 2.87.0: the wide frame: shown, asked, its size and bands, why not. */
	int wide;
	int wide_asked;
	int wide_w, wide_h;
	double wide_left, wide_right;
	char wide_why[48];
	char screen[24];
	int nov;
	char overlays[RQ_DEBUG_OV][24];
};

void rq_debug_init(void);
void rq_debug_unload_mod(const char *mod);
int rq_debug_swallows(int code);
int rq_debug_wants_frame(void);
void rq_debug_tick(void);
void rq_debug_draw(void);
void rq_debug_add_verts(int n);
/* After each present, with the performance counter before and after SDL_GL_SwapWindow. */
void rq_debug_on_present(uint64_t swap_start, uint64_t swap_end);
/* Each sact_Update, drawn or not. */
void rq_debug_on_update(void);
int rq_debug_snapshot(struct rq_debug_view *out);
int rq_lua_debug_action(struct lua_State *L);
int rq_lua_debug_stats(struct lua_State *L);
const char *rq_lua_caller_mod(struct lua_State *L);
/* priv.deprecated(call, instead[, console]) (2.70.0): a mod's first call of a deprecated call,
 * noted once in the log; lua/deprecated.lua wraps those calls with it after the rest of rq. */
int rq_lua_deprecated(struct lua_State *L);
void rq_deprecated_lua_open(struct lua_State *L, int rq_index);
int rq_key_from_name(const char *name);
/* Base screen id plus open overlay ids (vault, status, battle, item-previews). */
void rq_ui_layers(char *screen, int screen_n, char overlays[][24], int max_ov, int *n_ov);
/* Master volume on the Config Sound tab, 0–100, and its mute box. */
int rq_sound_master_pct(void);
int rq_sound_master_muted(void);
void rq_sound_master_add(int delta_pct);
void rq_sound_master_toggle_mute(void);

void rq_ui_init(void);
void rq_ui_on_present(void);
/* Before the window's picture is swapped in (2.67.0): a shot of the window as shown. */
void rq_ui_before_swap(void);
/* The stall watch (2.31.0): handle_events logs one line when rq.on_frame has not started for 10 s
 * (the game pumps events without its update, or a callback has not returned); its numbers as text
 * for rqmod-ctl where; its clock restarted after a pause. */
void rq_stall_watch(void);
void rq_stall_watch_text(char *buf, size_t n);
void rq_stall_watch_reset(void);
/* True in an rq.on_frame callback itself, not in a game function it called (2.46.0). */
int rq_frame_direct(void);
/* The AIN functions on the game's call stack, innermost first, as one line of names. */
void rq_ain_stack_line(char *buf, size_t n, int max);
void rq_ui_on_parts_input(void);
int rq_ui_wants_frame(void);
void rq_ui_on_update(void);
int rq_ui_cmd_ui(char **json_out, char *err, int errsz);
int rq_path_grid(char **json_out, int whole, char *err, int errsz);
int rq_path_cell_on_mesh(int x, int z);
int rq_path_goto(int x, int z, int pick_portal, char **json_out, char *err, int errsz);
int rq_path_step(int dx, int dz, char **json_out, char *err, int errsz);
int rq_ui_cmd_hover(const char *id, char *err, int errsz);
int rq_ui_cmd_shot(const char *path, char *err, int errsz);
int rq_ui_cmd_cgdump(const char *args, char **json_out, char *err, int errsz);
void rq_ui_set_paused(int on);
int rq_ui_paused(void);
int rq_ui_cmd_press(const char *id, char *err, int errsz);
int rq_ui_cmd_drag(const char *src, const char *dst, char *err, int errsz);
int rq_ui_has_control(const char *id);
int rq_agent_set(const char *id, const char *label, int button, int hover_only);
/* HUD rect. Listed while registered. hover/press click that rectangle. */
int rq_agent_set_rect(const char *id, const char *label, int x, int y, int w, int h);
void rq_agent_clear(const char *id);
int rq_mods_json(char **json_out);
/* JSON {"version", "entries":[{name, kind}]} of the engine's rq.* before mods load; caller frees. */
char *rq_api_dump_json(void);
void rq_ui_note_sprite_text(int sp_no, const char *sjis);
void rq_ui_clear_sprite_text(int sp_no);

#define RQ_VERSION "2.92.0"
/* The project's stage, after the version in the window title and the main menu's banner (2.59.2);
 * "" since the public beta ended (2.91.3). */
#define RQ_STAGE ""

struct rq_qbattle_skill {
	int id;
	int uses;
	int enabled;
	char name[80];
};

struct rq_qbattle_unit {
	int id;
	int no;
	char name[80];
};

struct rq_qbattle {
	int up;
	int n_allies;
	int n_enemies;
	int n_skills;
	int n_log;
	struct rq_qbattle_unit allies[8];
	struct rq_qbattle_unit enemies[8];
	struct rq_qbattle_skill skills[48];
	char log[24][180];
};

int rq_query_battle(struct rq_qbattle *out);
int rq_query_chara_named(int id);
int rq_query_unit_recruited(int id);
int rq_lua_party_get(struct lua_State *L);
int rq_lua_party_set(struct lua_State *L);
/* The internal calls of rq.battle.start (lua/basics.lua), set in the private table at priv. */
void rq_state_private(struct lua_State *L, int priv);
int rq_lua_random_seed(struct lua_State *L);
int rq_lua_random_fix(struct lua_State *L);
/* hll/Math.c: every roll of the game and the loader. A negative value stops fixing. */
/* hll/MonsterInfo.c (2.40.0): the model table for rq.monster.models and model. count returns the
 * entries (the file's in *file_count), or -1 when the table cannot be read. */
int rq_models_count(int *file_count);
bool rq_model_info(int i, char **name, char **poly, float *scale, float *x, float *y, float *z, int *motions);
int rq_model_derive(int slot, int base, float scale, float x, float y, float z, bool textures);
/* The motions a mod's model gives: 0 idle, 1 attack, 2 big attack, 4 damage, and since 2.89.0
 * RQ_MOTION_WALK the walk a party's figure made from the model plays (the game's monsters have no
 * motion 5, and the game never asks a monster for it). */
#define RQ_MOTIONS 6
#define RQ_MOTION_WALK 5
/* 2.73.0: a mod's model from its own file: the base's entry with its folder "*g<number>\<stem>" and
 * the motions 0, 1, 2, 4 and 5 the file's animations (motion[k], Shift-JIS, NULL for none), played
 * whole (frames[k] each). Returns the entry's index as rq_model_derive does. */
int rq_model_derive_file(int slot, int base, float scale, float x, float y, float z, const char *stem,
                         const char *const motion[RQ_MOTIONS], const int frames[RQ_MOTIONS]);
/* 2.73.0: a game model with an animations file: the base's entry with its folder marked
 * "*<number>\<base's folder>" (as for textures of its own, which it may have too) and each of the
 * motions 0, 1, 2, 4 and 5 the file plays (motion[k], Shift-JIS; NULL keeps the base's) played whole
 * (frames[k] each). Returns the entry's index as rq_model_derive does. */
int rq_model_derive_moves(int slot, int base, float scale, float x, float y, float z, bool textures,
                          const char *const motion[RQ_MOTIONS], const int frames[RQ_MOTIONS]);
/* 2.80.0: the party's figure from another entry (from: any entry's place, a game model's or a mod's
 * model's), copied whole with its folder at the scale given, its motion 1 the walk (a mod's model's
 * motion RQ_MOTION_WALK since 2.89.0), or its idle when it has none; copied again whenever that
 * mod's model is. Returns the entry's index as rq_model_derive does. */
int rq_model_derive_figure(int slot, int from, float scale);
/* modloader_query.c (2.80.0): a class's name, 1 to 8, as rq.chara.get and rq.ui.get give it (the
 * game's, or a mod's from rq.chara.class); set takes NULL or "" for the game's again. */
const char *rq_class_name(int job);
void rq_class_name_set(int job, const char *name);
/* modloader_model.c (2.73.0): model_file_stage, model_file_commit and model_file_drop for
 * lua/monster.lua, set in the private table at priv; the models' count and files' bytes for
 * rq.debug.stats. */
void rq_model_private(struct lua_State *L, int priv);
void rq_model_stats(int *count, size_t *bytes);
/* hll/ReignEngine.c: the model each plugin keeps under `key` (the name the game loads) is loaded
 * again at its next load with no copy on screen. */
void rq_reign_model_changed(const char *key);
/* hll/ReignEngine.c: a plugin lit by its light while `on` (a mod's fight background's light); its
 * lighting draw option, or -1 for no such plugin. */
int rq_reign_set_lit(int plugin, bool on);
/* hll/ReignEngine.c (2.83.0): a mod's hold on a plugin's camera (rq.camera). While held, the game's
 * SetCamera* calls keep its pose aside; rq_reign_camera_pose gives the game's pose (game true) or
 * the one drawn, each as x, y, z (as the game gives them), pitch, yaw, roll in degrees and the field
 * of view; rq_reign_camera_set draws a pose while held (a field of view of 0 or less the game's).
 * Each is false for no such plugin. */
bool rq_reign_camera_hold(int plugin, bool on);
bool rq_reign_camera_held(int plugin);
bool rq_reign_camera_pose(int plugin, bool game, float out[7]);
bool rq_reign_camera_set(int plugin, const float pose[7]);
/* modloader_effect.c (2.77.0): a mod's 3D effects (lua/effects.lua) in the private table at priv;
 * rq_effect_reap, after the plugins' motions move on (MarmotModelEngine's Update, which Rance Quest
 * calls once a frame, and BuildModel), releases the instances of the effects that reached their
 * last frame, before they are drawn again; rq_effect_plugin_gone forgets a released plugin's. */
void rq_effect_private(struct lua_State *L, int priv);
void rq_effect_reap(void);
void rq_effect_plugin_gone(int plugin);
void rq_random_seed(int seed);
void rq_random_fix(int value);
int rq_random_int(int max);
float rq_random_float(void);
int rq_query_facts(char **json_out);
void rq_query_bind(struct lua_State *L);
void rq_sandbox_install(struct lua_State *L);
struct rq_mod_node;
/* Registers a mod folder (with its id and dependencies) and makes the mod's own global
 * table. Returns its index, or -1. */
int rq_sandbox_add_mod(struct lua_State *L, const char *dir, const struct rq_mod_node *node);
/* After the mod's init.lua: ok with its return value on top of the stack (popped). */
void rq_sandbox_mod_done(struct lua_State *L, int mod, int ok);
/* Snapshots rq and the standard tables; with mod >= 0, first logs what that mod's init.lua
 * added, changed or removed in them since the last snapshot. */
void rq_sandbox_watch(struct lua_State *L, int mod);
/* rq.mod.get, id and list, in the rq table at rq_idx. */
void rq_sandbox_open(struct lua_State *L, int rq_idx);
/* rq.mod.info and rq.mod.updates (2.85.0, modloader_updates.c) on rq.mod, after rq_sandbox_open,
 * the private calls of Config's RQ MOD page and the title's mark, then src/lua/updates.lua. */
void rq_updates_open(struct lua_State *L, int rq_idx);
/* Gives the function at fidx mod's global table as its _ENV. */
void rq_sandbox_set_env(struct lua_State *L, int fidx, int mod);
/* The id of the mod whose code is nearest on the call stack, as rq.mod.id gives it; NULL
 * outside a mod. */
const char *rq_sandbox_caller_id(struct lua_State *L);
/* run_as_mod(id, fn, ...): fn run as that mod, as the call stack shows it (2.60.0, scene files). */
int rq_lua_run_as_mod(struct lua_State *L);

/* hll/MsgSkip.c: a read flag of its own for one line of mod text. */
int rq_msgskip_number(const char *mod, const char *text);

int rq_dialog_open(void);
int rq_dialog_has(const char *id);
int rq_dialog_json(char **json_out);
int rq_dialog_hover(const char *id, char *err, int errsz);
int rq_dialog_press(const char *id, char *err, int errsz);

#else

static inline void rq_mods_early_init(void) {}
static inline void rq_mods_init(struct ain *ain) { (void)ain; }
static inline void rq_crash_crumb(const char *what, int a, int b) { (void)what; (void)a; (void)b; }
static inline void rq_crash_vm_error(const char *msg) { (void)msg; }
static inline void rq_crash_test(void) {}
static inline void rq_mods_on_vm_call(int fno, int struct_page)
{
	(void)fno;
	(void)struct_page;
}
static inline bool rq_mods_swallow_msgbox(const char *title, const char *msg)
{
	(void)title;
	(void)msg;
	return false;
}
static inline void rq_mods_agent_start(void) {}
static inline void rq_log(const char *fmt, ...) { (void)fmt; }
static inline const char *rq_build_stamp(void) { return ""; }
static inline void rq_format_sp_now(char *buf, size_t n)
{
	if (buf && n)
		buf[0] = 0;
}
static inline void rq_window_title(char *buf, size_t n, const char *game_utf)
{
	if (!buf || !n)
		return;
	snprintf(buf, n, "%s - XSystem4", game_utf ? game_utf : "Rance Quest");
}
static inline int rq_loot_install(struct ain *ain) { (void)ain; return 0; }
static inline int rq_loot_syscall(int code) { (void)code; return 0; }
static inline int rq_chest_install(struct ain *ain) { (void)ain; return 0; }
static inline int rq_chest_syscall(int code) { (void)code; return 0; }
static inline int rq_orb_install(struct ain *ain) { (void)ain; return 0; }
static inline int rq_orb_syscall(int code) { (void)code; return 0; }
static inline int rq_skill_install(struct ain *ain) { (void)ain; return 0; }
static inline int rq_skill_syscall(int code) { (void)code; return 0; }
static inline int rq_counter_install(struct ain *ain) { (void)ain; return 0; }
static inline int rq_counter_syscall(int code) { (void)code; return 0; }
static inline int rq_battle_install(struct ain *ain) { (void)ain; return 0; }
static inline int rq_battle_syscall(int code) { (void)code; return 0; }
static inline int rq_shop_install(struct ain *ain) { (void)ain; return 0; }
static inline int rq_shop_syscall(int code) { (void)code; return 0; }
static inline int rq_chara_syscall(int code) { (void)code; return 0; }
static inline int rq_roster_syscall(int code) { (void)code; return 0; }
static inline bool rq_image_has(int id) { (void)id; return false; }
static inline struct cg *rq_image_load(int id) { (void)id; return NULL; }
static inline bool rq_image_has_big(void) { return false; }
static inline const void *rq_image_big_for(const void *px, int w, int h) { (void)px; (void)w; (void)h; return NULL; }
static inline bool rq_image_metrics(int id, struct cg_metrics *out) { (void)id; (void)out; return false; }
static inline int rq_events_syscall(int code) { (void)code; return 0; }
static inline int rq_scene_syscall(int code) { (void)code; return 0; }
static inline int rq_image_syscall(int code) { (void)code; return 0; }
static inline void rq_battle_flames_clear(void) {}
static inline void rq_battle_forget(void) {}
static inline void rq_battle_marks_live(int on) { (void)on; }
static inline int rq_item_syscall(int code) { (void)code; return 0; }
static inline void rq_item_mark_stale(void) {}
static inline void rq_roster_apply(int iic) { (void)iic; }
static inline void rq_roster_mark_stale(void) {}
static inline int rq_hud_syscall(int code) { (void)code; return 0; }
static inline int rq_hud_tick(void) { return 0; }
static inline int rq_sprite_tick(void) { return 0; }
static inline void rq_sprite_frame_begin(void) { }
static inline bool rq_sprite_is_mod(struct sprite *sp) { (void)sp; return false; }
static inline bool rq_wide_stretched(int no) { (void)no; return false; }
static inline bool rq_wide_free(int no) { (void)no; return false; }
static inline void rq_hud_draw(void) {}
static inline int rq_hud_block_mouse(void) { return 0; }
static inline int rq_hud_block_keys(void) { return 0; }
static inline int rq_hud_key_blocked(int code) { (void)code; return 0; }
static inline int rq_hud_capture_mouse(void) { return 0; }
static inline int rq_hud_captured(void) { return 0; }
static inline int rq_hud_choosing(void) { return 0; }
static inline void rq_saves_wait_parent(void) {}
static inline void rq_saves_init(char **save_dir) { (void)save_dir; }
static inline const char *rq_saves_base_dir(void) { return NULL; }
static inline void rq_saves_on_game_save(const char *filename) { (void)filename; }
static inline void rq_saves_on_game_load(const char *filename) { (void)filename; }
static inline void rq_saves_on_game_delete(const char *filename) { (void)filename; }
static inline int rq_saves_syscall(int code) { (void)code; return 0; }
static inline void rq_ui_init(void) {}
static inline void rq_ui_on_present(void) {}
static inline void rq_ui_before_swap(void) {}
static inline void rq_stall_watch(void) {}
static inline void rq_ui_on_parts_input(void) {}
static inline int rq_ui_wants_frame(void) { return 0; }
static inline void rq_ui_on_update(void) {}
static inline void rq_ui_note_sprite_text(int sp_no, const char *sjis)
{
	(void)sp_no;
	(void)sjis;
}
static inline void rq_ui_clear_sprite_text(int sp_no) { (void)sp_no; }

#endif

void sys_show_simple_message_box(unsigned flags, const char *title, const char *msg);

/* RQ MOD (2.79.0, video.c): a mod's name for the window in the game's place; NULL or "" for the
 * game's. gfx_window_name gives the name the window shows, the mod's or the game's, in UTF-8. */
void gfx_set_window_name(const char *utf8);
void gfx_window_name(char *buf, size_t n);

#endif /* RQ_MODLOADER_H */
