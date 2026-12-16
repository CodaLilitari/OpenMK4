#include "mci_cue.h"
#include "hook.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* WinMM MCI command/flag constants (avoid pulling mmsystem.h / winmm.lib
 * into the standalone proxy DLL; values are fixed Win32 ABI constants). */
#define OMK4_MCI_OPEN                   0x0803u
#define OMK4_MCI_CLOSE                  0x0804u
#define OMK4_MCI_PLAY                   0x0806u
#define OMK4_MCI_STOP                   0x0808u
#define OMK4_MCI_PAUSE                  0x0809u
#define OMK4_MCI_SET                    0x080Du
#define OMK4_MCI_STATUS                 0x0814u

#define OMK4_MCI_OPEN_TYPE              0x00002000u
#define OMK4_MCI_OPEN_TYPE_ID           0x00001000u
#define OMK4_MCI_SET_TIME_FORMAT        0x00000400u
#define OMK4_MCI_STATUS_ITEM            0x00000100u
#define OMK4_MCI_TRACK                  0x00000010u

#define OMK4_MCI_FORMAT_MILLISECONDS    0u
#define OMK4_MCI_FORMAT_MSF             2u
#define OMK4_MCI_FORMAT_TMSF            10u

#define OMK4_MCI_STATUS_LENGTH          1u
#define OMK4_MCI_STATUS_POSITION        2u
#define OMK4_MCI_STATUS_NUMBER_OF_TRACKS 3u
#define OMK4_MCI_STATUS_MODE            4u
#define OMK4_MCI_STATUS_MEDIA_PRESENT   5u
#define OMK4_MCI_CDA_STATUS_TYPE_TRACK  0x00004001u

#define OMK4_MCI_MODE_STOP              0x0000020Du
#define OMK4_MCI_MODE_PLAY              0x0000020Eu
#define OMK4_MCI_CDA_TRACK_AUDIO        0x00000440u
#define OMK4_MCI_CDA_TRACK_OTHER        0x00000441u
#define OMK4_MCI_DEVTYPE_CD_AUDIO       516u

#define OMK4_MCI_DEVICE_ID              0x4D4Bu /* synthetic ID for cue MCI */

#define OMK4_CD_BYTES_PER_SEC           (2352ULL * 75ULL)

/* Standard Win32 32-bit MCI parameter layouts (pack 1 per mmsystem.h). */
#pragma pack(push, 1)
struct omk4_mci_open_parms {
    DWORD dwCallback;
    UINT  wDeviceID;
    LPCSTR lpstrDeviceType;
    LPCSTR lpstrElementName;
    LPCSTR lpstrAlias;
};

struct omk4_mci_set_parms {
    DWORD dwCallback;
    DWORD dwTimeFormat;
    DWORD dwAudio;
};

struct omk4_mci_status_parms {
    DWORD dwCallback;
    DWORD dwReturn;
    DWORD dwItem;
    DWORD dwTrack;
};
#pragma pack(pop)

static const char *skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    return p;
}

static BOOL get_file_size64(const char *path, ULONGLONG *out)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad))
        return FALSE;
    *out = ((ULONGLONG)fad.nFileSizeHigh << 32) | (ULONGLONG)fad.nFileSizeLow;
    return TRUE;
}

BOOL omk4_cue_load(const char *cue_path, struct omk4_cd_toc *out)
{
    FILE *f;
    char dir[MAX_PATH];
    char line[512];
    char cur_file[MAX_PATH];
    const char *sep;
    size_t dir_len = 0;

    if (!cue_path || !out)
        return FALSE;
    memset(out, 0, sizeof(*out));
    cur_file[0] = '\0';

    sep = strrchr(cue_path, '\\');
    {
        const char *fsep = strrchr(cue_path, '/');
        if (fsep && (!sep || fsep > sep))
            sep = fsep;
    }
    if (sep) {
        dir_len = (size_t)(sep - cue_path + 1);
        if (dir_len >= sizeof(dir))
            return FALSE;
        memcpy(dir, cue_path, dir_len);
        dir[dir_len] = '\0';
    } else {
        dir[0] = '\0';
    }

    f = fopen(cue_path, "r");
    if (!f)
        return FALSE;

    while (fgets(line, sizeof(line), f)) {
        const char *p = skip_ws(line);
        if (_strnicmp(p, "FILE ", 5) == 0) {
            const char *q1, *q2;
            p = skip_ws(p + 5);
            if (*p == '"') {
                q1 = p + 1;
                q2 = strchr(q1, '"');
                if (q2 && (size_t)(q2 - q1) < sizeof(cur_file)) {
                    memcpy(cur_file, q1, (size_t)(q2 - q1));
                    cur_file[q2 - q1] = '\0';
                }
            }
        } else if (_strnicmp(p, "TRACK ", 6) == 0 && cur_file[0] != '\0') {
            int tnum = 0;
            char ttype[64];
            if (sscanf(p + 6, "%d %63s", &tnum, ttype) == 2 &&
                tnum >= 1 && tnum <= OMK4_MAX_CD_TRACKS &&
                out->count < OMK4_MAX_CD_TRACKS) {
                char bin_path[MAX_PATH * 2];
                ULONGLONG bytes = 0;
                struct omk4_cd_track *tr;

                if (strlen(dir) + strlen(cur_file) >= sizeof(bin_path))
                    continue;
                strcpy(bin_path, dir);
                strcat(bin_path, cur_file);
                if (!get_file_size64(bin_path, &bytes))
                    continue;

                tr = &out->tracks[out->count++];
                tr->number = tnum;
                tr->is_audio = (_stricmp(ttype, "AUDIO") == 0) ? 1 : 0;
                tr->seconds = (DWORD)(bytes / OMK4_CD_BYTES_PER_SEC);
                tr->frames = (DWORD)((bytes % OMK4_CD_BYTES_PER_SEC) / 2352ULL);
            }
        }
    }
    fclose(f);
    return out->count > 0;
}

typedef DWORD (WINAPI *mciSendCommandA_fn)(UINT, UINT, DWORD, DWORD);

static mciSendCommandA_fn g_orig_mciSendCommandA;
static struct omk4_cd_toc g_toc;
static DWORD g_time_format = OMK4_MCI_FORMAT_MSF;
static int g_playing = 0;

static const struct omk4_cd_track *find_track(DWORD num)
{
    int i;
    for (i = 0; i < g_toc.count; i++) {
        if ((DWORD)g_toc.tracks[i].number == num)
            return &g_toc.tracks[i];
    }
    return NULL;
}

static DWORD encode_length(const struct omk4_cd_track *tr)
{
    DWORD mins = tr->seconds / 60u;
    DWORD secs = tr->seconds % 60u;
    if (g_time_format == OMK4_MCI_FORMAT_MILLISECONDS)
        return tr->seconds * 1000u + (tr->frames * 1000u) / 75u;
    /* Both MSF and TMSF length queries pack (min | sec<<8 | frame<<16). */
    return (mins & 0xFFu) | ((secs & 0xFFu) << 8) | ((tr->frames & 0xFFu) << 16);
}

static DWORD WINAPI omk4_mciSendCommandA(
    UINT dev_id, UINT msg, DWORD flags, DWORD param)
{
    if (msg == OMK4_MCI_OPEN && param) {
        struct omk4_mci_open_parms *op = (struct omk4_mci_open_parms *)param;
        BOOL is_cdaudio = FALSE;
        if ((flags & OMK4_MCI_OPEN_TYPE_ID) &&
            LOWORD((DWORD_PTR)op->lpstrDeviceType) == OMK4_MCI_DEVTYPE_CD_AUDIO) {
            is_cdaudio = TRUE;
        } else if ((flags & OMK4_MCI_OPEN_TYPE) && op->lpstrDeviceType &&
                   _stricmp(op->lpstrDeviceType, "cdaudio") == 0) {
            is_cdaudio = TRUE;
        }
        if (is_cdaudio) {
            op->wDeviceID = OMK4_MCI_DEVICE_ID;
            g_time_format = OMK4_MCI_FORMAT_MSF;
            g_playing = 0;
            return 0;
        }
    }

    if (dev_id == OMK4_MCI_DEVICE_ID) {
        switch (msg) {
        case OMK4_MCI_CLOSE:
            g_playing = 0;
            return 0;
        case OMK4_MCI_SET:
            if ((flags & OMK4_MCI_SET_TIME_FORMAT) && param) {
                struct omk4_mci_set_parms *sp = (struct omk4_mci_set_parms *)param;
                g_time_format = sp->dwTimeFormat;
            }
            return 0;
        case OMK4_MCI_PLAY:
            g_playing = 1;
            return 0;
        case OMK4_MCI_STOP:
        case OMK4_MCI_PAUSE:
            g_playing = 0;
            return 0;
        case OMK4_MCI_STATUS:
            if ((flags & OMK4_MCI_STATUS_ITEM) && param) {
                struct omk4_mci_status_parms *st = (struct omk4_mci_status_parms *)param;
                switch (st->dwItem) {
                case OMK4_MCI_STATUS_MEDIA_PRESENT:
                    st->dwReturn = 1;
                    return 0;
                case OMK4_MCI_STATUS_NUMBER_OF_TRACKS:
                    st->dwReturn = (DWORD)g_toc.count;
                    return 0;
                case OMK4_MCI_STATUS_MODE:
                    st->dwReturn = g_playing ? OMK4_MCI_MODE_PLAY : OMK4_MCI_MODE_STOP;
                    return 0;
                case OMK4_MCI_CDA_STATUS_TYPE_TRACK: {
                    const struct omk4_cd_track *tr = find_track(st->dwTrack);
                    if (!tr)
                        return 1;
                    st->dwReturn = tr->is_audio
                        ? OMK4_MCI_CDA_TRACK_AUDIO
                        : OMK4_MCI_CDA_TRACK_OTHER;
                    return 0;
                }
                case OMK4_MCI_STATUS_LENGTH:
                    if (flags & OMK4_MCI_TRACK) {
                        const struct omk4_cd_track *tr = find_track(st->dwTrack);
                        if (!tr)
                            return 1;
                        st->dwReturn = encode_length(tr);
                        return 0;
                    }
                    st->dwReturn = 0;
                    return 0;
                case OMK4_MCI_STATUS_POSITION:
                    st->dwReturn = (flags & OMK4_MCI_TRACK) ? (st->dwTrack & 0xFFu) : 1u;
                    return 0;
                default:
                    st->dwReturn = 0;
                    return 0;
                }
            }
            return 0;
        default:
            return 0;
        }
    }

    return g_orig_mciSendCommandA(dev_id, msg, flags, param);
}

void omk4_install_mci_cue_if_configured(void)
{
    char cue_path[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("OMK4_CD_CUE", cue_path, sizeof(cue_path));
    if (n == 0 || n >= sizeof(cue_path))
        return;
    if (!omk4_cue_load(cue_path, &g_toc)) {
        omk4_log("openmk4-hook: OMK4_CD_CUE=%s failed to load tracks", cue_path);
        return;
    }
    if (omk4_install_iat_hook(OMK4_CD_IAT_MCISEND_VA, "mciSendCommandA",
                              (void *)omk4_mciSendCommandA,
                              (void **)&g_orig_mciSendCommandA)) {
        omk4_log("openmk4-hook: MCI CUE provider active (%d tracks from %s)",
                 g_toc.count, cue_path);
    }
}
