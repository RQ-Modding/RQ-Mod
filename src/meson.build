version_h = vcs_tag(command : ['git', 'describe', 'HEAD'],
                    fallback : 'unknown version',
                    input : 'version.h.in',
                    output : 'version.h')

# sources for xsystem4
xsystem4 = [version_h,
            'audio.c',
            'audio_meta.c',
            'audio_mixer.c',
            'asset_manager.c',
            'base64.c',
            'cJSON.c',
            'draw.c',
            'effect.c',
            'ffi.c',
            'font_freetype.c',
            'font_fnl.c',
            'rq_compose.c',
            'rq_letters.c',
            'format.c',
            'hacks.c',
            'heap.c',
            'icon.c',
            'id_pool.c',
            'input.c',
            'json.c',
            'msgqueue.c',
            'page.c',
            'pad.c',
            'resume.c',
            'savedata.c',
            'scene.c',
            'screenshot.c',
            'sprite.c',
            'rq_pixels.c',
            'swf.c',
            'swf_check.c',
            'system4.c',
            'text.c',
            'util.c',
            'video.c',
            'win32_ui.c',
            'vm.c',

            '3d/collision.c',
            '3d/debug.c',
            '3d/model.c',
            '3d/mpr.c',
            '3d/parser.c',
            '3d/particle.c',
            '3d/reign.c',
            '3d/renderer.c',
            '3d/rq_effect.c',
            '3d/rq_glb.c',
            '3d/rq_layout.c',
            '3d/rq_textures.c',
            '3d/s3de.c',
            '3d/save.c',

            'dungeon/dgn.c',
            'dungeon/dtx.c',
            'dungeon/dungeon.c',
            'dungeon/generator.c',
            'dungeon/map.c',
            'dungeon/mtrand43.c',
            'dungeon/polyobj.c',
            'dungeon/renderer.c',
            'dungeon/skybox.c',
            'dungeon/tes.c',

            'parts/construction.c',
            'parts/debug.c',
            'parts/flash.c',
            'parts/flat.c',
            'parts/input.c',
            'parts/layoutbox.c',
            'parts/message.c',
            'parts/motion.c',
            'parts/parts.c',
            'parts/render.c',
            'parts/text.c',
            'parts/save.c',

            'hll/ACXLoader.c',
            'hll/ADVSYS.c',
            'hll/AFAFactory.c',
            'hll/AliceLogo.c',
            'hll/AliceLogo2.c',
            'hll/AliceLogo3.c',
            'hll/AliceLogo4.c',
            'hll/AliceLogo5.c',
            'hll/AnteaterADVEngine.c',
            'hll/Array.c',
            'hll/BanMisc.c',
            'hll/Bitarray.c',
            'hll/CalcTable.c',
            'hll/CGManager.c',
            'hll/CharSpriteManager.c',
            'hll/ChipmunkSpriteEngine.c',
            'hll/ChrLoader.c',
            'hll/CommonSystemData.c',
            'hll/Confirm.c',
            'hll/Confirm2.c',
            'hll/Confirm3.c',
            'hll/CrayfishLogViewer.c',
            'hll/Cursor.c',
            'hll/DALKDemo.c',
            'hll/DALKEDemo.c',
            'hll/Data.c',
            'hll/DataFile.c',
            'hll/Discord.c',
            'hll/DrawDungeon.c',
            'hll/DrawEffect.c',
            'hll/DrawGraph.c',
            'hll/DrawMovie.c',
            'hll/DrawNumeral.c',
            'hll/DrawPluginManager.c',
            'hll/DrawRain.c',
            'hll/DrawRipple.c',
            'hll/DrawSimpleText.c',
            'hll/DrawSnow.c',
            'hll/File.c',
            'hll/File2.c',
            'hll/FileOperation.c',
            'hll/FillAngle.c',
            'hll/GoatGUIEngine.c',
            'hll/Gpx2Plus.c',
            'hll/GUIEngine.c',
            'hll/HTTPDownloader.c',
            'hll/iarray.c',
            'hll/IbisInputEngine.c',
            'hll/InputDevice.c',
            'hll/InputString.c',
            'hll/KiwiSoundEngine.c',
            'hll/LoadCG.c',
            'hll/MADLoader.c',
            'hll/MainEXFile.c',
            'hll/MainSurface.c',
            'hll/MamanyoDemo.c',
            'hll/MamanyoSDemo.c',
            'hll/MarmotModelEngine.c',
            'hll/Math.c',
            'hll/MapLoader.c',
            'hll/MenuMsg.c',
            'hll/MonsterInfo.c',
            'hll/MsgLogManager.c',
            'hll/MsgLogViewer.c',
            'hll/MsgSkip.c',
            'hll/MusicSystem.c',
            'hll/NewFont.c',
            'hll/OutputLog.c',
            'hll/P3MapSprite.c',
            'hll/P3SquareSprite.c',
            'hll/PassRegister.c',
            'hll/PastelChime2.c',
            'hll/PartsEngine.c',
            'hll/PixelRestore.c',
            'hll/PlayDemo.c',
            'hll/PlayMovie.c',
            'hll/ReignEngine.c',
            'hll/SACT2.c',
            'hll/SengokuRanceFont.c',
            'hll/SoundFilePlayer.c',
            'hll/Sound2ex.c',
            'hll/StoatSpriteEngine.c',
            'hll/StretchHelper.c',
            'hll/SystemService.c',
            'hll/SystemServiceEx.c',
            'hll/Timer.c',
            'hll/Toushin3Loader.c',
            'hll/vmAnime.c',
            'hll/vmArray.c',
            'hll/vmCG.c',
            'hll/vmChrLoader.c',
            'hll/vmCursor.c',
            'hll/vmDalkGaiden.c',
            'hll/vmData.c',
            'hll/vmDialog.c',
            'hll/vmDrawGauge.c',
            'hll/vmDrawMsg.c',
            'hll/vmDrawNumber.c',
            'hll/vmFile.c',
            'hll/vmGraph.c',
            'hll/vmGraphQuake.c',
            'hll/vmKey.c',
            'hll/vmMapLoader.c',
            'hll/vmMsgLog.c',
            'hll/vmMusic.c',
            'hll/vmSound.c',
            'hll/vmSprite.c',
            'hll/vmString.c',
            'hll/vmSurface.c',
            'hll/vmSystem.c',
            'hll/vmTimer.c',
            'hll/ValueEncryption.c',
            'hll/VSFile.c',
]

xsystem4_deps = [libm, zlib, sdl2, ft2, ffi, cglm, sndfile, png, libsys4_dep] + gl_deps

if avcodec.found() and avformat.found() and avutil.found() and swscale.found()
    xsystem4 += 'movie_ffmpeg.c'
    xsystem4_deps += [avcodec, avformat, avutil, swscale]
else
    xsystem4 += 'movie_plmpeg.c'
endif

if get_option('debugger').allowed()
    add_project_arguments('-DDEBUGGER_ENABLED', language : 'c')
    xsystem4 += 'debug.c'
    xsystem4 += 'debug_info.c'
    xsystem4 += 'debugger_cmd.c'
    xsystem4 += 'debugger_dap.c'
    if chibi.found()
        xsystem4_deps += chibi
        xsystem4 += 'debugger_scm.c'
        add_project_arguments('-DHAVE_SCHEME', language : 'c')
    endif
    if readline.found()
        xsystem4_deps += readline
        add_project_arguments('-DHAVE_READLINE', language : 'c')
    endif
endif

static_link_args = []
if host_machine.system() == 'windows'
    static_link_args = ['-static', '-lstdc++', '-lcomdlg32', '-lcomctl32']
endif

winsys = 'console'
if get_option('buildtype').startswith('release')
    winsys = 'windows'
endif

# cgltf (MIT, third_party/cgltf): a mod's glTF models (3d/rq_glb.c).
exe_inc = [incdir, include_directories('../third_party/cgltf')]
exe_link = []

# RQ MOD icon: the window icon (embedded PNG) and, on Windows, the exe icon.
rq_py = find_program('python3', 'python', required: true)
xsystem4 += custom_target(
    'rq_icon_png_c',
    input: '../res/rq-mod.png',
    output: 'rq_icon_png.c',
    command: [rq_py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_icon_png'])
add_project_arguments('-DRQ_ICON', language : 'c')
if host_machine.system() == 'windows'
    xsystem4 += import('windows').compile_resources('../res/xsystem4.rc',
        include_directories : include_directories('../res'))
endif

if get_option('profile')
    add_project_arguments('-DRQ_PROFILE', '-DRQ_PROFILE_FORCE', language : 'c')
    winsys = 'console'
elif get_option('modloader')
    add_project_arguments('-DRQ_PROFILE', language : 'c')
endif

if get_option('profile') or get_option('modloader')
    xsystem4 += 'profile.c'
endif

if get_option('modloader')
    add_project_arguments('-DRQ_MODLOADER', language : 'c')
    lua_inc = include_directories('../third_party/lua')
    lua_lib = static_library('lua54',
                             '../third_party/lua/onelua.c',
                             c_args : ['-DMAKE_LIB', '-Wno-unused-parameter',
                                       '-Wno-implicit-fallthrough'],
                             include_directories : lua_inc)
    py = find_program('python3', 'python', required: true)
    rq_stamp = custom_target(
        'rq_build_stamp_c',
        output: 'rq_build_stamp.c',
        command: [py, meson.current_source_dir() / 'gen_build_stamp.py', '@OUTPUT@'],
        build_always_stale: true)
    rq_uikit = custom_target(
        'rq_uikit_lua_c',
        input: 'lua/uikit.lua',
        output: 'rq_uikit_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_uikit_lua'])
    rq_uikit_hub = custom_target(
        'rq_uikit_hub_lua_c',
        input: 'lua/uikit_hub.lua',
        output: 'rq_uikit_hub_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_uikit_hub_lua'])
    rq_dialog = custom_target(
        'rq_dialog_lua_c',
        input: 'lua/dialog.lua',
        output: 'rq_dialog_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_dialog_lua'])
    rq_uikit_vault = custom_target(
        'rq_uikit_vault_lua_c',
        input: 'lua/uikit_vault.lua',
        output: 'rq_uikit_vault_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_uikit_vault_lua'])
    rq_uikit_windows = custom_target(
        'rq_uikit_windows_lua_c',
        input: 'lua/uikit_windows.lua',
        output: 'rq_uikit_windows_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_uikit_windows_lua'])
    # rq.uikit.travel_map (2.81.0): the world map with the mods' places to pick.
    rq_uikit_map = custom_target(
        'rq_uikit_map_lua_c',
        input: 'lua/uikit_map.lua',
        output: 'rq_uikit_map_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_uikit_map_lua'])
    rq_uikit_town = custom_target(
        'rq_uikit_town_lua_c',
        input: 'lua/uikit_town.lua',
        output: 'rq_uikit_town_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_uikit_town_lua'])
    # rq.town (2.81.0): a hub of a mod's own, a part of the kit.
    rq_town = custom_target(
        'rq_town_lua_c',
        input: 'lua/town.lua',
        output: 'rq_town_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_town_lua'])
    # The title screen's link to the RQ MOD Discord server (2.59.2): its Lua and the icon, a PNG.
    rq_title = custom_target(
        'rq_title_lua_c',
        input: 'lua/title.lua',
        output: 'rq_title_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_title_lua'])
    rq_discord_png = custom_target(
        'rq_discord_png_c',
        input: '../res/discord.png',
        output: 'rq_discord_png.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_discord_png'])
    rq_config = custom_target(
        'rq_config_lua_c',
        input: 'lua/config.lua',
        output: 'rq_config_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_config_lua'])
    rq_sprite = custom_target(
        'rq_sprite_lua_c',
        input: 'lua/sprite.lua',
        output: 'rq_sprite_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_sprite_lua'])
    rq_scene = custom_target(
        'rq_scene_lua_c',
        input: 'lua/scene.lua',
        output: 'rq_scene_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_scene_lua'])
    rq_scene_file = custom_target(
        'rq_scene_file_lua_c',
        input: 'lua/scene_file.lua',
        output: 'rq_scene_file_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_scene_file_lua'])
    rq_beeps = custom_target(
        'rq_beeps_lua_c',
        input: 'lua/beeps.lua',
        output: 'rq_beeps_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_beeps_lua'])
    rq_playroom = custom_target(
        'rq_playroom_lua_c',
        input: 'lua/playroom.lua',
        output: 'rq_playroom_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_playroom_lua'])
    rq_scene_check = custom_target(
        'rq_scene_check_lua_c',
        input: 'lua/scene_check.lua',
        output: 'rq_scene_check_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_scene_check_lua'])
    rq_ids = custom_target(
        'rq_ids_lua_c',
        input: 'lua/ids.lua',
        output: 'rq_ids_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_ids_lua'])
    rq_battle_lua = custom_target(
        'rq_battle_lua_c',
        input: 'lua/battle.lua',
        output: 'rq_battle_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_battle_lua'])
    rq_status_lua = custom_target(
        'rq_status_lua_c',
        input: 'lua/status.lua',
        output: 'rq_status_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_status_lua'])
    rq_gamebutton_lua = custom_target(
        'rq_gamebutton_lua_c',
        input: 'lua/gamebutton.lua',
        output: 'rq_gamebutton_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_gamebutton_lua'])
    rq_skilllist_lua = custom_target(
        'rq_skilllist_lua_c',
        input: 'lua/skilllist.lua',
        output: 'rq_skilllist_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_skilllist_lua'])
    rq_gamedata_lua = custom_target(
        'rq_gamedata_lua_c',
        input: 'lua/gamedata.lua',
        output: 'rq_gamedata_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_gamedata_lua'])
    rq_dungeon_lua = custom_target(
        'rq_dungeon_lua_c',
        input: 'lua/dungeon.lua',
        output: 'rq_dungeon_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_dungeon_lua'])
    rq_basics_lua = custom_target(
        'rq_basics_lua_c',
        input: 'lua/basics.lua',
        output: 'rq_basics_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_basics_lua'])
    rq_monster_lua = custom_target(
        'rq_monster_lua_c',
        input: 'lua/monster.lua',
        output: 'rq_monster_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_monster_lua'])
    rq_combat_lua = custom_target(
        'rq_combat_lua_c',
        input: 'lua/combat.lua',
        output: 'rq_combat_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_combat_lua'])
    rq_choices_lua = custom_target(
        'rq_choices_lua_c',
        input: 'lua/choices.lua',
        output: 'rq_choices_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_choices_lua'])
    rq_quests_lua = custom_target(
        'rq_quests_lua_c',
        input: 'lua/quests.lua',
        output: 'rq_quests_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_quests_lua'])
    rq_owngame_lua = custom_target(
        'rq_owngame_lua_c',
        input: 'lua/owngame.lua',
        output: 'rq_owngame_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_owngame_lua'])
    rq_credits_lua = custom_target(
        'rq_credits_lua_c',
        input: 'lua/credits.lua',
        output: 'rq_credits_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_credits_lua'])
    rq_skills_lua = custom_target(
        'rq_skills_lua_c',
        input: 'lua/skills.lua',
        output: 'rq_skills_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_skills_lua'])
    rq_cast_lua = custom_target(
        'rq_cast_lua_c',
        input: 'lua/cast.lua',
        output: 'rq_cast_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_cast_lua'])
    # rq.world.place, the quests' places and the quest list by place (2.81.0).
    rq_places_lua = custom_target(
        'rq_places_lua_c',
        input: 'lua/places.lua',
        output: 'rq_places_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_places_lua'])
    # rq.cgmode: CG mode's entries of a mod's own (2.82.0).
    rq_cgmode_lua = custom_target(
        'rq_cgmode_lua_c',
        input: 'lua/cgmode.lua',
        output: 'rq_cgmode_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_cgmode_lua'])
    # rq.trivia: Trivia's entries of a mod's own (2.82.0).
    rq_trivia_lua = custom_target(
        'rq_trivia_lua_c',
        input: 'lua/trivia.lua',
        output: 'rq_trivia_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_trivia_lua'])
    # rq.camera, rq.battle.motion and on_shown (2.83.0).
    rq_camera_lua = custom_target(
        'rq_camera_lua_c',
        input: 'lua/camera.lua',
        output: 'rq_camera_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_camera_lua'])
    # rq.lang: language packs, the game's text in another language (2.90.0).
    rq_lang_lua = custom_target(
        'rq_lang_lua_c',
        input: 'lua/lang.lua',
        output: 'rq_lang_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_lang_lua'])
    # RQ MOD's own texts in English (2.91.0): the file the game folder gets (xsystem4/lang/en.json),
    # also built into the exe, so a pack's translation of them has the English to fall back on.
    rq_lang_en_json = custom_target(
        'rq_lang_en_json_c',
        input: '../dist/xsystem4/lang/en.json',
        output: 'rq_lang_en_json.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_lang_en_json'])
    # The gamepad in the game's code: the left stick walking a quest's map in its own direction,
    # a fight's selection turned the keys' way by an arrow (2.84.0).
    rq_padmap_lua = custom_target(
        'rq_padmap_lua_c',
        input: 'lua/pad.lua',
        output: 'rq_padmap_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_padmap_lua'])
    rq_combat_more_lua = custom_target(
        'rq_combat_more_lua_c',
        input: 'lua/combat_more.lua',
        output: 'rq_combat_more_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_combat_more_lua'])
    rq_missing_skills_lua = custom_target(
        'rq_missing_skills_lua_c',
        input: 'lua/missing_skills.lua',
        output: 'rq_missing_skills_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_missing_skills_lua'])
    rq_knownskills_lua = custom_target(
        'rq_knownskills_lua_c',
        input: 'lua/knownskills.lua',
        output: 'rq_knownskills_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_knownskills_lua'])
    # Config's RQ MOD page: what is newer, from RQ Manager's file (2.85.0).
    rq_updates_lua = custom_target(
        'rq_updates_lua_c',
        input: 'lua/updates.lua',
        output: 'rq_updates_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_updates_lua'])
    rq_deprecated_lua = custom_target(
        'rq_deprecated_lua_c',
        input: 'lua/deprecated.lua',
        output: 'rq_deprecated_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_deprecated_lua'])
    rq_timers_lua = custom_target(
        'rq_timers_lua_c',
        input: 'lua/timers.lua',
        output: 'rq_timers_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_timers_lua'])
    rq_backgrounds_lua = custom_target(
        'rq_backgrounds_lua_c',
        input: 'lua/backgrounds.lua',
        output: 'rq_backgrounds_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_backgrounds_lua'])
    rq_effects_lua = custom_target(
        'rq_effects_lua_c',
        input: 'lua/effects.lua',
        output: 'rq_effects_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_effects_lua'])
    rq_savedata_lua = custom_target(
        'rq_savedata_lua_c',
        input: 'lua/savedata.lua',
        output: 'rq_savedata_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_savedata_lua'])
    rq_statuspage_lua = custom_target(
        'rq_statuspage_lua_c',
        input: 'lua/statuspage.lua',
        output: 'rq_statuspage_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_statuspage_lua'])
    rq_castle_lua = custom_target(
        'rq_castle_lua_c',
        input: 'lua/castle.lua',
        output: 'rq_castle_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_castle_lua'])
    rq_item_lua = custom_target(
        'rq_item_lua_c',
        input: 'lua/item.lua',
        output: 'rq_item_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_item_lua'])
    rq_music_lua = custom_target(
        'rq_music_lua_c',
        input: 'lua/music.lua',
        output: 'rq_music_lua.c',
        command: [py, meson.current_source_dir() / 'gen_lua_embed.py', '@INPUT@', '@OUTPUT@', 'rq_music_lua'])
    xsystem4 += ['modloader.c', 'modloader_order.c', 'modloader_sandbox.c', 'modloader_query.c',
                 'modloader_agent.c', 'modloader_ui.c', 'modloader_path.c',
                 'modloader_dialog.c',
                 'modloader_loot.c',
                 'modloader_hud.c', 'modloader_orb.c', 'modloader_skill.c', 'modloader_state.c', 'modloader_states.c', 'modloader_speed.c', 'modloader_sound.c', 'modloader_music.c', 'modloader_gametext.c', 'modloader_texts.c', 'rq_texts_walk.c',
                 'modloader_counter.c', 'modloader_battle.c',
                 'modloader_chara.c', 'modloader_shop.c',
                 'modloader_debug.c', 'modloader_discord.c',
                 'modloader_saves.c', 'modloader_roster.c', 'modloader_crash.c', 'modloader_events.c', 'modloader_scene.c', 'modloader_anim.c', 'modloader_image.c', 'modloader_texture.c', 'modloader_model.c', 'modloader_effect.c', 'modloader_item.c',
                 'modloader_uikit.c', 'modloader_config.c', 'modloader_pad.c', 'modloader_updates.c', 'modloader_sprite.c', 'modloader_unwind.c', 'modloader_ids.c', 'modloader_numbers.c', 'modloader_lang.c', rq_stamp, rq_uikit, rq_uikit_hub, rq_uikit_vault, rq_uikit_windows, rq_uikit_map, rq_uikit_town, rq_town, rq_dialog, rq_title, rq_discord_png, rq_config, rq_sprite, rq_scene, rq_scene_file, rq_playroom, rq_beeps, rq_scene_check, rq_ids, rq_battle_lua, rq_status_lua, rq_music_lua, rq_item_lua, rq_castle_lua, rq_statuspage_lua, rq_gamebutton_lua, rq_skilllist_lua, rq_gamedata_lua, rq_dungeon_lua, rq_basics_lua, rq_backgrounds_lua, rq_timers_lua, rq_effects_lua, rq_monster_lua, rq_combat_lua, rq_choices_lua, rq_quests_lua, rq_owngame_lua, rq_credits_lua, rq_skills_lua, rq_missing_skills_lua, rq_cast_lua, rq_places_lua, rq_cgmode_lua, rq_trivia_lua, rq_camera_lua, rq_lang_lua, rq_lang_en_json, rq_padmap_lua, rq_combat_more_lua, rq_knownskills_lua, rq_savedata_lua, rq_updates_lua, rq_deprecated_lua]
    if host_machine.system() == 'windows'
        static_link_args += ['-lpsapi', '-lshell32', '-lole32']
    endif
    # Animated WebP as a moving picture (rq.image, 2.25.0).
    xsystem4_deps += dependency('libwebpdemux', static : static_libs)
    exe_inc += lua_inc
    exe_link += lua_lib
endif

executable('xsystem4', xsystem4,
           dependencies : xsystem4_deps,
           c_args : ['-Wno-unused-parameter'],
           link_args : static_link_args,
           link_with : exe_link,
           include_directories : exe_inc,
           win_subsystem : winsys,
           install : true)
