#include "engine_types.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef TARGET_PSP
#include <malloc.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <pspmpeg.h>
#endif

/*
 * ============================================================================
 * PSP 333 MHz Media Engine `sceMpeg` Hardware Cutscene Decoder (v0.13.5)
 * ============================================================================
 * Loads `data/video/video_catalog.txt` (generated from retail FNV `.bik` files)
 * and initializes PSP's hardware `sceMpeg` H.264/MPEG-PS ringbuffer pipeline
 * when a PSP-native `.pmf`/`.mps` cutscene stream is present; seamlessly falls
 * back to our 3D widescreen Benny intro when absent so gameplay never stalls.
 */

static int  g_media_inited = 0;
static int  g_mpeg_hw_ok = 0;
static int  g_videos_cataloged = 0;
static char g_intro_path[512];
static char g_active_video_path[512];
static char g_active_audio_path[512];
static char g_media_sidecar_dir[256];
static int  g_intro_is_pmf = 0;

void media_set_sidecar_dir(const char *sidecar_dir) {
    if (sidecar_dir && sidecar_dir[0]) snprintf(g_media_sidecar_dir, sizeof(g_media_sidecar_dir), "%.255s", sidecar_dir);
    else g_media_sidecar_dir[0] = '\0';
}

#ifdef TARGET_PSP
static SceUID             g_vid_fd = -1;
static SceOff             g_vid_size = 0;
static SceOff             g_vid_pos = 0;
static SceMpeg            g_mpeg;
static SceMpegRingbuffer  g_ring;
static SceMpegStream     *g_avc_stream = NULL;
static void              *g_ring_mem = NULL;
static void              *g_mpeg_mem = NULL;
static void              *g_avc_es = NULL;
static SceMpegAu          g_avc_au;
static int                g_avc_active = 0;

static SceInt32 mpeg_ring_cb(ScePVoid pData, SceInt32 iNumPackets, ScePVoid pParam) {
    (void)pParam;
    if (g_vid_fd < 0 || iNumPackets <= 0) return 0;
    SceInt32 req = iNumPackets * 2048;
    if (g_vid_pos >= g_vid_size) return 0;
    if (g_vid_pos + (SceOff)req > g_vid_size) req = (SceInt32)(g_vid_size - g_vid_pos);
    SceInt32 rd = sceIoRead(g_vid_fd, pData, req);
    if (rd <= 0) return 0;
    g_vid_pos += (SceOff)rd;
    return rd / 2048;
}
#endif

static int ends_with_ci(const char *s, const char *suf) {
    size_t sl = strlen(s), fl = strlen(suf);
    if (sl < fl) return 0;
    return strcasecmp(s + sl - fl, suf) == 0;
}

void media_init(const char *data_dir) {
    if (g_media_inited) return;
    g_media_inited = 1;
    g_mpeg_hw_ok = 0;
    g_videos_cataloged = 0;
    g_intro_path[0] = '\0';
    g_intro_is_pmf = 0;

#ifdef TARGET_PSP
    if (sceMpegInit() == 0) {
        g_mpeg_hw_ok = 1;
    }
#endif

    if (!data_dir || !data_dir[0]) return;
    char cat_p[512];
    snprintf(cat_p, sizeof(cat_p), "%s/video/video_catalog.txt", data_dir);
    FILE *fp = fopen(cat_p, "r");
    if (!fp) {
        snprintf(cat_p, sizeof(cat_p), "%s/video_catalog.txt", data_dir);
        fp = fopen(cat_p, "r");
    }
    if (fp) {
        char line[320];
        while (fgets(line, sizeof(line), fp)) {
            size_t len = strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
            char *sp = strchr(line, ' ');
            if (!sp || !sp[1]) continue;
            char *rel = sp + 1;
            while (*rel == ' ' || *rel == '\t') rel++;
            if (!*rel) continue;
            /* Split 3-token format `VIDEO video/<stem>.mps video/<stem>.mp3` on whitespace! */
            char *aud_rel = NULL;
            char *sp2 = rel;
            while (*sp2 && *sp2 != ' ' && *sp2 != '\t') sp2++;
            if (*sp2) {
                *sp2++ = '\0';
                while (*sp2 == ' ' || *sp2 == '\t') sp2++;
                if (*sp2) {
                    aud_rel = sp2;
                    char *sp3 = aud_rel;
                    while (*sp3 && *sp3 != ' ' && *sp3 != '\t') sp3++;
                    *sp3 = '\0';
                }
            }
            g_videos_cataloged++;
            if (!g_intro_path[0] && (strstr(rel, "intro") || strstr(rel, "Intro"))) {
                snprintf(g_intro_path, sizeof(g_intro_path), "%.255s/%.220s", data_dir, rel);
                FILE *chk = fopen(g_intro_path, "rb");
                if (chk) {
                    fclose(chk);
                } else if (g_media_sidecar_dir[0]) {
                    snprintf(g_intro_path, sizeof(g_intro_path), "%.255s/%.220s", g_media_sidecar_dir, rel);
                }
                if (aud_rel && aud_rel[0]) {
                    snprintf(g_active_audio_path, sizeof(g_active_audio_path), "%.255s/%.220s", data_dir, aud_rel);
                    FILE *achk = fopen(g_active_audio_path, "rb");
                    if (achk) {
                        fclose(achk);
                    } else if (g_media_sidecar_dir[0]) {
                        snprintf(g_active_audio_path, sizeof(g_active_audio_path), "%.255s/%.220s", g_media_sidecar_dir, aud_rel);
                    }
                }
                g_intro_is_pmf = (ends_with_ci(rel, ".pmf") || ends_with_ci(rel, ".mps")) ? 1 : 0;
            }
        }
        fclose(fp);
    }

    /* Direct probe for native PSP PMF intro cutscene if user converted FNVIntro.pmf */
    if (!g_intro_is_pmf) {
        char pmf_probe[384];
        snprintf(pmf_probe, sizeof(pmf_probe), "%s/video/fnvintro.pmf", data_dir);
        FILE *pf = fopen(pmf_probe, "rb");
        if (pf) {
            fclose(pf);
            snprintf(g_intro_path, sizeof(g_intro_path), "%s", pmf_probe);
            g_intro_is_pmf = 1;
            if (g_videos_cataloged == 0) g_videos_cataloged = 1;
        }
    }
}

int media_mpeg_ready(void) {
    return g_mpeg_hw_ok;
}

int media_has_intro_stream(void) {
    return (g_mpeg_hw_ok && g_intro_is_pmf && g_intro_path[0]) ? 1 : 0;
}

int media_start_intro(void) {
#ifdef TARGET_PSP
    if (!media_has_intro_stream()) return -1;
    media_stop_intro();

    g_vid_fd = sceIoOpen(g_intro_path, PSP_O_RDONLY, 0777);
    if (g_vid_fd < 0) return -1;
    g_vid_size = sceIoLseek(g_vid_fd, 0, PSP_SEEK_END);
    sceIoLseek(g_vid_fd, 0, PSP_SEEK_SET);
    uint8_t hdr[2048];
    if (sceIoRead(g_vid_fd, hdr, sizeof(hdr)) < 2048) { media_stop_intro(); return -1; }

    SceInt32 ring_sz = sceMpegRingbufferQueryMemSize(256);
    SceInt32 mpeg_sz = sceMpegQueryMemSize(0);
    if (ring_sz <= 0 || mpeg_sz <= 0) { media_stop_intro(); return -1; }
    g_ring_mem = memalign(64, (size_t)ring_sz);
    g_mpeg_mem = memalign(64, (size_t)mpeg_sz);
    if (!g_ring_mem || !g_mpeg_mem) { media_stop_intro(); return -1; }

    if (sceMpegRingbufferConstruct(&g_ring, 256, g_ring_mem, ring_sz, mpeg_ring_cb, NULL) != 0 ||
        sceMpegCreate(&g_mpeg, g_mpeg_mem, mpeg_sz, &g_ring, 512, 0, 0) != 0) {
        media_stop_intro();
        return -1;
    }

    SceMpegAvcMode mode;
    mode.iUnk0 = -1;
    mode.iPixelFormat = SCE_MPEG_AVC_FORMAT_5650;
    sceMpegAvcDecodeMode(&g_mpeg, &mode);

    SceInt32 stream_off = 2048;
    sceMpegQueryStreamOffset(&g_mpeg, hdr, &stream_off);
    g_vid_pos = (SceOff)stream_off;
    sceIoLseek(g_vid_fd, g_vid_pos, PSP_SEEK_SET);

    g_avc_stream = sceMpegRegistStream(&g_mpeg, 0, 0);
    g_avc_es = sceMpegMallocAvcEsBuf(&g_mpeg);
    if (!g_avc_stream || !g_avc_es || sceMpegInitAu(&g_mpeg, g_avc_es, &g_avc_au) != 0) {
        media_stop_intro();
        return -1;
    }
    g_avc_active = 1;
    return 0;
#else
    return -1;
#endif
}

int media_decode_intro_frame(uint16_t *rgb565_512x272) {
#ifdef TARGET_PSP
    if (!g_avc_active || !rgb565_512x272) return -1;
    SceInt32 avail = sceMpegRingbufferAvailableSize(&g_ring);
    if (avail > 0) sceMpegRingbufferPut(&g_ring, avail, avail);
    SceInt32 unk = 0;
    if (sceMpegGetAvcAu(&g_mpeg, g_avc_stream, &g_avc_au, &unk) != 0) {
        return -1;
    }
    SceInt32 init_pic = 0;
    if (sceMpegAvcDecode(&g_mpeg, &g_avc_au, 512, rgb565_512x272, &init_pic) != 0) {
        return -1;
    }
    return init_pic;
#else
    (void)rgb565_512x272;
    return -1;
#endif
}

void media_stop_intro(void) {
#ifdef TARGET_PSP
    if (g_avc_es) { sceMpegFreeAvcEsBuf(&g_mpeg, g_avc_es); g_avc_es = NULL; }
    if (g_avc_stream) { sceMpegUnRegistStream(g_mpeg, g_avc_stream); g_avc_stream = NULL; }
    if (g_avc_active || g_mpeg_mem) { sceMpegDelete(&g_mpeg); }
    if (g_ring_mem) { sceMpegRingbufferDestruct(&g_ring); free(g_ring_mem); g_ring_mem = NULL; }
    if (g_mpeg_mem) { free(g_mpeg_mem); g_mpeg_mem = NULL; }
    if (g_vid_fd >= 0) { sceIoClose(g_vid_fd); g_vid_fd = -1; }
    g_avc_active = 0;
#endif
    if (g_active_audio_path[0]) {
        audio_stop_voice();
    }
}

const char *media_get_intro_path(void) {
    return g_intro_path;
}

const char *media_get_active_video_path(void) {
    return g_active_video_path;
}

const char *media_get_active_audio_path(void) {
    return g_active_audio_path;
}

/*
 * v0.22.0 Paired Cutscene Opener:
 * Resolves video/<stem>.mps (or .pmf) + paired video/<stem>.mp3 across Hybrid dual-root VFS
 * (`disc0:/` -> `ms0:/PSP/GAME/FNVPSP/data/`), kicks off hardware ME MP3 audio, and arms sceMpeg!
 */
int media_open_cutscene(const EngineState *s, const char *stem) {
    g_active_video_path[0] = '\0';
    g_active_audio_path[0] = '\0';
    if (!s || !stem || !stem[0]) return -1;

    char low[128];
    size_t i = 0;
    for (; stem[i] && i + 1 < sizeof(low); i++) {
        if (stem[i] == '.') break;
        low[i] = (char)tolower((unsigned char)stem[i]);
    }
    low[i] = '\0';

    char rel[192];
    const char *exts[2] = { ".mps", ".pmf" };
    int found_vid = 0;
    for (int e = 0; e < 2 && !found_vid; e++) {
        snprintf(rel, sizeof(rel), "video/%s%s", low, exts[e]);
        if (assets_resolve_file_path(s, rel, g_active_video_path, sizeof(g_active_video_path)) == 0) {
            found_vid = 1;
            break;
        }
        snprintf(rel, sizeof(rel), "video/%.127s%s", stem, exts[e]);
        if (assets_resolve_file_path(s, rel, g_active_video_path, sizeof(g_active_video_path)) == 0) {
            found_vid = 1;
            break;
        }
    }
    if (!found_vid) return -1;

    snprintf(g_intro_path, sizeof(g_intro_path), "%.511s", g_active_video_path);
    g_intro_is_pmf = 1;

    snprintf(rel, sizeof(rel), "video/%s.mp3", low);
    if (assets_resolve_file_path(s, rel, g_active_audio_path, sizeof(g_active_audio_path)) != 0) {
        snprintf(rel, sizeof(rel), "video/%.127s.mp3", stem);
        assets_resolve_file_path(s, rel, g_active_audio_path, sizeof(g_active_audio_path));
    }
    if (g_active_audio_path[0]) {
        audio_play_cutscene_mp3(g_active_audio_path);
    }
#ifdef TARGET_PSP
    if (g_mpeg_hw_ok) {
        media_start_intro();
    }
#endif
    return 0;
}

void media_shutdown(void) {
    if (!g_media_inited) return;
    media_stop_intro();
#ifdef TARGET_PSP
    if (g_mpeg_hw_ok) {
        sceMpegFinish();
        g_mpeg_hw_ok = 0;
    }
#endif
    g_media_inited = 0;
}

void media_get_status(char *out_buf, size_t out_sz) {
    if (!out_buf || out_sz == 0) return;
    snprintf(out_buf, out_sz, "%s | VID:%d%s",
             g_mpeg_hw_ok ? "ME MPEG:READY" : "ME MPEG:HOST",
             g_videos_cataloged,
             g_intro_is_pmf ? " (PMF)" : "");
}
