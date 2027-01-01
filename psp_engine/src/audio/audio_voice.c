#include "engine_v2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int audio_me_play_voice_mem(const uint8_t *mp3, uint32_t sz);

/*
 * Dual-Indexed On-Disk Voice Streamer (data/voice_index.pvox + per-DLC voices_*.pvpk):
 *   - Keeps ONLY the 408-byte Fnv2VoiceIndexHeader in RAM!
 *   - Resolves exact (pack_id, offset, size) via voice_index.pvox (sorted by
 *     (voice_type_id, info_form_id) so spans[vt] is 100% contiguous and O(log N) searchable!),
 *     streams MP3 directly into the Media Engine sceMp3 decoder, and ducks radio/music!
 */
static int lookup_pvox_entry(const EngineV2 *e, uint32_t info_fid, uint8_t vt, Fnv2VoiceEntry *out) {
    if (!e || !e->voice_index_loaded || !out) return -1;
    char p[320];
    snprintf(p, sizeof(p), "%.255s/data/voice_index.pvox", e->vfs.base_dir[0] ? e->vfs.base_dir : ".");
    FILE *fp = fopen(p, "rb");
    if (!fp) return -1;

    /* 1. Fast O(log N) binary search inside contiguous spans[vt] when vt is known */
    if (vt < FNV2_VOICE_TYPE_COUNT && e->voice_hdr.spans[vt].count > 0u) {
        uint32_t s0 = e->voice_hdr.spans[vt].first_idx;
        uint32_t cnt = e->voice_hdr.spans[vt].count;
        if (info_fid != 0u) {
            uint32_t lo = 0, hi = cnt;
            while (lo < hi) {
                uint32_t mid = lo + (hi - lo) / 2u;
                long off = (long)e->voice_hdr.table_offset + (long)(s0 + mid) * (long)sizeof(Fnv2VoiceEntry);
                Fnv2VoiceEntry ve;
                if (fseek(fp, off, SEEK_SET) != 0 || fread(&ve, 1, sizeof(ve), fp) != sizeof(ve)) break;
                if (ve.info_form_id < info_fid) lo = mid + 1u;
                else if (ve.info_form_id > info_fid) hi = mid;
                else { *out = ve; fclose(fp); return 0; }
            }
        }
        /* VoiceType fallback: play rotating line from spans[vt] */
        uint32_t pick = s0 + (e->audio_voice_played % cnt);
        long off = (long)e->voice_hdr.table_offset + (long)pick * (long)sizeof(Fnv2VoiceEntry);
        if (fseek(fp, off, SEEK_SET) == 0 && fread(out, 1, sizeof(*out), fp) == sizeof(*out)) {
            fclose(fp); return 0;
        }
    }

    /* 2. If info_fid is non-zero, search across all non-empty voice-type spans */
    if (info_fid != 0u) {
        for (uint32_t v = 0; v < FNV2_VOICE_TYPE_COUNT; v++) {
            uint32_t cnt = e->voice_hdr.spans[v].count;
            if (cnt == 0u) continue;
            uint32_t s0 = e->voice_hdr.spans[v].first_idx;
            uint32_t lo = 0, hi = cnt;
            while (lo < hi) {
                uint32_t mid = lo + (hi - lo) / 2u;
                long off = (long)e->voice_hdr.table_offset + (long)(s0 + mid) * (long)sizeof(Fnv2VoiceEntry);
                Fnv2VoiceEntry ve;
                if (fseek(fp, off, SEEK_SET) != 0 || fread(&ve, 1, sizeof(ve), fp) != sizeof(ve)) break;
                if (ve.info_form_id < info_fid) lo = mid + 1u;
                else if (ve.info_form_id > info_fid) hi = mid;
                else { *out = ve; fclose(fp); return 0; }
            }
        }
    }
    fclose(fp);
    return -1;
}

int audio_play_voice_formid(EngineV2 *e, uint32_t info_form_id, uint8_t fallback_vt) {
    if (!e) return -1;

    Fnv2VoiceEntry ve;
    if (lookup_pvox_entry(e, info_form_id, fallback_vt, &ve) == 0 && ve.size >= 4u) {
        void *mp3 = NULL;
        if (pak_vfs_read_range(&e->vfs, ve.pack_id, ve.offset, ve.size, &mp3) == 0 && mp3) {
            audio_me_play_voice_mem((const uint8_t *)mp3, ve.size);
            free(mp3);
            e->last_voice_form_id = ve.info_form_id;
            e->voice_ducking = 1;
            e->audio_voice_played++;
            return 0;
        }
    }

    /* Fallback direct keyed lookup in mounted .pvpk */
    if (info_form_id != 0u) {
        void *mp3 = NULL; uint32_t msz = 0;
        if (pak_vfs_read_record(&e->vfs, FNV2_KIND_VOICE, info_form_id, &mp3, &msz) == 0 && mp3) {
            audio_me_play_voice_mem((const uint8_t *)mp3, msz);
            free(mp3);
            e->last_voice_form_id = info_form_id;
            e->voice_ducking = 1;
            e->audio_voice_played++;
            return 0;
        }
    }
    return -1;
}
