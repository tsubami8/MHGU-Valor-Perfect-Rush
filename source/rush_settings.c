#include "rush_settings.h"

extern int forge_fs_mountSaveData(void);
extern void forge_fs_unmountSaveData(void);
extern int forge_fs_fileExists(const char *);
extern int forge_fs_openFile(const char *, int, uint32_t *);
extern int forge_fs_closeFile(uint32_t);
extern int forge_fs_getFileSize(uint32_t, int64_t *);
extern int forge_fs_readFile(uint32_t, int64_t, void *, uint32_t);
extern uint32_t sdk_create(const char *, int64_t) __asm__("_ZN2nn2fs10CreateFileEPKcx");
extern uint32_t sdk_write(uint32_t, int64_t, const void *, uint32_t, const uint32_t *)
    __asm__("_ZN2nn2fs9WriteFileENS0_10FileHandleExPKvjRKNS0_11WriteOptionE");
extern uint32_t sdk_commit(const char *) __asm__("_ZN2nn2fs14CommitSaveDataEPKc");

extern bool igCollapsingHeader_TreeNodeFlags(const char *, int);
extern bool igCombo_Str(const char *, int *, const char *, int);
extern void igTextUnformatted(const char *, const char *);

static const char profile_file[] = "savedata:/valor_rush_profile.cfg";
static RushProfile selected = RUSH_ICEBORNE;
static bool loaded, settings_error;

RushProfile rush_selected_profile(void)
{
    if (loaded || !forge_fs_mountSaveData()) return selected;
    if (forge_fs_fileExists(profile_file)) {
        uint32_t handle;
        uint8_t value;
        int64_t size;
        bool valid = false;
        if (forge_fs_openFile(profile_file, 1, &handle)) {
            valid = forge_fs_getFileSize(handle, &size) && size >= (int64_t)sizeof value &&
                    forge_fs_readFile(handle, 0, &value, sizeof value) && value <= RUSH_SUNBREAK;
            forge_fs_closeFile(handle);
        }
        if (valid) selected = (RushProfile)value;
        settings_error = !valid;
    }
    forge_fs_unmountSaveData();
    loaded = true;
    return selected;
}

static bool save_profile(uint8_t value)
{
    if (!forge_fs_mountSaveData()) return false;
    uint32_t handle;
    bool saved = false;
    if ((forge_fs_fileExists(profile_file) || sdk_create(profile_file, sizeof value) == 0) &&
        forge_fs_openFile(profile_file, 2, &handle)) {
        const uint32_t flush = 1;
        saved = sdk_write(handle, 0, &value, sizeof value, &flush) == 0;
        forge_fs_closeFile(handle);
    }
    if (saved) saved = sdk_commit("savedata") == 0;
    forge_fs_unmountSaveData();
    return saved;
}

void forge_onImGuiRender(void)
{
    if (!igCollapsingHeader_TreeNodeFlags("英勇片手剑 · 致命连击##ValorPerfectRush", 0)) return;
    int choice = rush_selected_profile();
    if (igCombo_Str("动作值##ValorRushProfile", &choice, "冰原\0曙光\0", -1)) {
        if (save_profile((uint8_t)choice)) {
            selected = (RushProfile)choice;
            loaded = true;
            settings_error = false;
        } else {
            settings_error = true;
        }
    }
    if (settings_error) igTextUnformatted("动作值设置读写失败，请重新选择。", 0);
}
