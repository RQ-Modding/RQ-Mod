/* Optional Discord Rich Presence for the Rance Quest modding fork.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * Local IPC only (Discord's named pipe). No client secret and no public key.
 */

#ifdef RQ_MODLOADER

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

#ifdef _WIN32
typedef void *rq_handle;
__declspec(dllimport) rq_handle __stdcall CreateFileA(const char *, unsigned long, unsigned long, void *, unsigned long, unsigned long, rq_handle);
__declspec(dllimport) int __stdcall WriteFile(rq_handle, const void *, unsigned long, unsigned long *, void *);
__declspec(dllimport) int __stdcall ReadFile(rq_handle, void *, unsigned long, unsigned long *, void *);
__declspec(dllimport) int __stdcall PeekNamedPipe(rq_handle, void *, unsigned long, unsigned long *, unsigned long *, unsigned long *);
__declspec(dllimport) int __stdcall CloseHandle(rq_handle);
__declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
__declspec(dllimport) unsigned long long __stdcall GetTickCount64(void);
__declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char *, char *, unsigned long);
#define RQ_GENERIC_READ 0x80000000u
#define RQ_GENERIC_WRITE 0x40000000u
#define RQ_OPEN_EXISTING 3u
#define RQ_MOVE_REPLACE 0x1u
#define RQ_MOVE_WRITE_THROUGH 0x8u
#define RQ_INVALID_HANDLE ((rq_handle)(intptr_t)-1)
#endif

#include "system4.h"
#include "system4/ain.h"
#include "system4/ini.h"
#include "system4/string.h"

#include "cJSON.h"
#include "modloader.h"
#include "modloader_priv.h"

/* Public application id. Forks override it; this is not a secret. */
#define RQ_DISCORD_APP_DEFAULT "1565476265475964938"

static int g_inited;
static int g_disabled;
static char g_app_id[32];

static int g_exploring;
static int64_t g_start;
static int g_sent;
static int g_sent_exploring;
static int64_t g_sent_start;
static int g_sent_after_ready;
static unsigned g_nonce;
static int g_save_warned;

#ifdef _WIN32
static rq_handle g_pipe;
static int g_connected;
static unsigned long long g_last_try;
static char g_in[8192];
static int g_in_len;
#endif

static int id_ok(const char *s)
{
	int n = 0;
	if (!s || !s[0])
		return 0;
	for (; s[n]; n++) {
		if (s[n] < '0' || s[n] > '9' || n >= 20)
			return 0;
	}
	return 1;
}

static void set_app_id(const char *s)
{
	if (!id_ok(s))
		return;
	snprintf(g_app_id, sizeof g_app_id, "%s", s);
}

static void read_ini_id(const char *path)
{
	int n, i;
	struct ini_entry *ini = ini_parse(path, &n);
	if (!ini)
		return;
	for (i = 0; i < n; i++) {
		if (ini[i].name && !strcmp(ini[i].name->text, "DiscordApplicationId")
		    && ini[i].value.type == INI_STRING && ini[i].value.s)
			set_app_id(ini[i].value.s->text);
		ini_free_entry(&ini[i]);
	}
	free(ini);
}

static void config_path(char *dst, size_t n)
{
	snprintf(dst, n, "%s\\config.json", g_rq_exe_dir);
}

static cJSON *load_json(void)
{
	char path[RQ_PATH_MAX];
	FILE *fp;
	long sz;
	char *buf;
	cJSON *root;
	config_path(path, sizeof path);
	fp = rq_fopen(path, "rb");
	if (!fp)
		return NULL;
	if (fseek(fp, 0, SEEK_END) != 0) {
		fclose(fp);
		return NULL;
	}
	sz = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (sz < 0 || sz > (1 << 20)) {
		fclose(fp);
		return NULL;
	}
	buf = malloc((size_t)sz + 1);
	if (!buf) {
		fclose(fp);
		return NULL;
	}
	sz = (long)fread(buf, 1, (size_t)sz, fp);
	fclose(fp);
	buf[sz] = 0;
	root = cJSON_Parse(buf);
	free(buf);
	return root;
}

static void read_json_settings(void)
{
	cJSON *root, *id, *dis;
	root = load_json();
	if (!root)
		return;
	id = cJSON_GetObjectItemCaseSensitive(root, "discordApplicationId");
	if (cJSON_IsString(id))
		set_app_id(id->valuestring);
	dis = cJSON_GetObjectItemCaseSensitive(root, "disableDiscordRichPresence");
	if (cJSON_IsBool(dis))
		g_disabled = cJSON_IsTrue(dis);
	else if (cJSON_IsNumber(dis))
		g_disabled = dis->valuedouble != 0;
	cJSON_Delete(root);
}

static void save_disabled(void)
{
	char path[RQ_PATH_MAX], tmp[RQ_PATH_MAX];
	cJSON *root, *cur;
	char *text;
	FILE *fp;
	config_path(path, sizeof path);
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	root = load_json();
	if (!root)
		root = cJSON_CreateObject();
	if (!root) {
		if (!g_save_warned) {
			g_save_warned = 1;
			rq_log("Discord presence: could not write config.json");
		}
		return;
	}
	if (!cJSON_GetObjectItemCaseSensitive(root, "discordApplicationId"))
		cJSON_AddStringToObject(root, "discordApplicationId", g_app_id);
	cur = cJSON_GetObjectItemCaseSensitive(root, "disableDiscordRichPresence");
	if (cur)
		cJSON_ReplaceItemInObjectCaseSensitive(root, "disableDiscordRichPresence",
						       cJSON_CreateBool(g_disabled));
	else
		cJSON_AddBoolToObject(root, "disableDiscordRichPresence", g_disabled);
	text = cJSON_Print(root);
	cJSON_Delete(root);
	if (!text) {
		if (!g_save_warned) {
			g_save_warned = 1;
			rq_log("Discord presence: could not write config.json");
		}
		return;
	}
	fp = rq_fopen(tmp, "wb");
	if (!fp) {
		free(text);
		if (!g_save_warned) {
			g_save_warned = 1;
			rq_log("Discord presence: could not write config.json");
		}
		return;
	}
	fwrite(text, 1, strlen(text), fp);
	fputc('\n', fp);
	fclose(fp);
	free(text);
#ifdef _WIN32
	if (!rq_move_file(tmp, path, RQ_MOVE_REPLACE | RQ_MOVE_WRITE_THROUGH)) {
		if (!g_save_warned) {
			g_save_warned = 1;
			rq_log("Discord presence: could not replace config.json");
		}
	}
#else
	if (rename(tmp, path) != 0 && !g_save_warned) {
		g_save_warned = 1;
		rq_log("Discord presence: could not replace config.json");
	}
#endif
}

static void load_settings(void)
{
	char path[RQ_PATH_MAX];
	snprintf(g_app_id, sizeof g_app_id, "%s", RQ_DISCORD_APP_DEFAULT);
	g_disabled = 0;
	snprintf(path, sizeof path, "%s\\System40.ini", g_rq_game_dir);
	read_ini_id(path);
	snprintf(path, sizeof path, "%s\\System40.ini", g_rq_exe_dir);
	read_ini_id(path);
	read_json_settings();
}

#ifdef _WIN32
static void discord_disconnect(void)
{
	uint32_t hdr[2];
	unsigned long wrote = 0;
	if (g_pipe && g_pipe != RQ_INVALID_HANDLE) {
		hdr[0] = 2;
		hdr[1] = 0;
		WriteFile(g_pipe, hdr, sizeof hdr, &wrote, NULL);
		CloseHandle(g_pipe);
	}
	g_pipe = NULL;
	g_connected = 0;
	g_sent = 0;
	g_sent_after_ready = 0;
	g_in_len = 0;
	g_last_try = GetTickCount64();
}

static int write_full(rq_handle h, const void *buf, unsigned n)
{
	const unsigned char *p = buf;
	while (n) {
		unsigned long w = 0;
		if (!WriteFile(h, p, n, &w, NULL) || w == 0)
			return 0;
		p += w;
		n -= w;
	}
	return 1;
}

static int send_frame(uint32_t op, const char *json)
{
	uint32_t hdr[2];
	uint32_t len = json ? (uint32_t)strlen(json) : 0;
	if (!g_pipe || g_pipe == RQ_INVALID_HANDLE)
		return 0;
	hdr[0] = op;
	hdr[1] = len;
	if (!write_full(g_pipe, hdr, 8))
		return 0;
	if (len && !write_full(g_pipe, json, len))
		return 0;
	return 1;
}

static int send_activity(void)
{
	char body[512];
	const char *details;
	unsigned nonce = ++g_nonce;
	details = g_exploring ? "Exploring a Quest" : "Getting Ready for Quest";
	if (g_exploring && g_start > 0) {
		snprintf(body, sizeof body,
			 "{\"cmd\":\"SET_ACTIVITY\",\"nonce\":\"%u\",\"args\":{\"pid\":%lu,\"activity\":{\"details\":\"%s\",\"timestamps\":{\"start\":%lld}}}}",
			 nonce, (unsigned long)GetCurrentProcessId(), details, (long long)g_start);
	} else {
		snprintf(body, sizeof body,
			 "{\"cmd\":\"SET_ACTIVITY\",\"nonce\":\"%u\",\"args\":{\"pid\":%lu,\"activity\":{\"details\":\"%s\"}}}",
			 nonce, (unsigned long)GetCurrentProcessId(), details);
	}
	return send_frame(1, body);
}

static int connect_pipe(void)
{
	char hello[96];
	char override_name[128];
	int i, ntry;
	unsigned long nenv = GetEnvironmentVariableA("RQ_DISCORD_PIPE", override_name, sizeof override_name);
	ntry = (nenv > 0 && nenv < sizeof override_name) ? 1 : 10;
	for (i = 0; i < ntry; i++) {
		char name[160];
		rq_handle h;
		if (ntry == 1)
			snprintf(name, sizeof name, "%s", override_name);
		else
			snprintf(name, sizeof name, "\\\\.\\pipe\\discord-ipc-%d", i);
		h = CreateFileA(name, RQ_GENERIC_READ | RQ_GENERIC_WRITE, 0, NULL, RQ_OPEN_EXISTING, 0, NULL);
		if (h == RQ_INVALID_HANDLE)
			continue;
		g_pipe = h;
		g_connected = 1;
		g_in_len = 0;
		g_sent = 0;
		g_sent_after_ready = 0;
		snprintf(hello, sizeof hello, "{\"v\":1,\"client_id\":\"%s\"}", g_app_id);
		if (!send_frame(0, hello)) {
			discord_disconnect();
			return 0;
		}
		return 1;
	}
	return 0;
}

static void drain_pipe(void)
{
	unsigned long avail = 0, got = 0;
	if (!g_pipe)
		return;
	if (!PeekNamedPipe(g_pipe, NULL, 0, NULL, &avail, NULL)) {
		discord_disconnect();
		return;
	}
	if (avail > 0) {
		int room = (int)sizeof g_in - g_in_len;
		if (room <= 0) {
			discord_disconnect();
			return;
		}
		if (avail > (unsigned long)room)
			avail = (unsigned long)room;
		if (!ReadFile(g_pipe, g_in + g_in_len, avail, &got, NULL)) {
			discord_disconnect();
			return;
		}
		g_in_len += (int)got;
	}
	while (g_in_len >= 8) {
		uint32_t op, len;
		memcpy(&op, g_in, 4);
		memcpy(&len, g_in + 4, 4);
		if (len > 65536 || g_in_len < 8 + (int)len) {
			if (len > 65536)
				discord_disconnect();
			return;
		}
		if (op == 2) {
			discord_disconnect();
			return;
		}
		if (!g_sent_after_ready) {
			g_sent_after_ready = 1;
			g_sent = 0;
		}
		g_in_len -= 8 + (int)len;
		if (g_in_len > 0)
			memmove(g_in, g_in + 8 + len, (size_t)g_in_len);
	}
}
#else
static void discord_disconnect(void) {}
#endif

static void note_exploring(void)
{
	int ex = rq_dungeon_exploring() ? 1 : 0;
	if (ex && !g_exploring)
		g_start = (int64_t)time(NULL);
	if (!ex)
		g_start = 0;
	g_exploring = ex;
}

void rq_discord_tick(void)
{
#ifdef _WIN32
	unsigned long long now;
#endif
	if (!g_inited)
		return;
	note_exploring();
	if (g_disabled) {
#ifdef _WIN32
		if (g_connected)
			discord_disconnect();
#endif
		return;
	}
#ifdef _WIN32
	if (!g_connected) {
		now = GetTickCount64();
		if (g_last_try && now - g_last_try < 5000)
			return;
		g_last_try = now;
		if (!connect_pipe())
			return;
	} else {
		drain_pipe();
		if (!g_connected)
			return;
	}
	if (g_sent && g_sent_exploring == g_exploring && g_sent_start == g_start)
		return;
	if (!send_activity()) {
		discord_disconnect();
		return;
	}
	g_sent = 1;
	g_sent_exploring = g_exploring;
	g_sent_start = g_start;
#else
	(void)0;
#endif
}

/* Whether Rich Presence is on: Config's Other 2 shows it as a setting of its own (2.68.0; before,
 * a third checkbox written into the game's T_ConfigEtc2), set through config.lua's discord(). */
int rq_discord_enabled(void)
{
	return !g_disabled;
}

void rq_discord_set_enabled(int on)
{
	if ((on != 0) != g_disabled)
		return;
	g_disabled = !on;
	save_disabled();
	if (g_disabled)
		discord_disconnect();
#ifdef _WIN32
	else
		g_last_try = 0;
#endif
	rq_log("Discord Rich Presence %s", g_disabled ? "disabled" : "on");
}

void rq_discord_init(possibly_unused struct ain *ain)
{
	load_settings();
	g_inited = 1;
	rq_log("Discord Rich Presence %s, application id %s",
	       g_disabled ? "disabled" : "on", g_app_id);
}

#endif /* RQ_MODLOADER */
