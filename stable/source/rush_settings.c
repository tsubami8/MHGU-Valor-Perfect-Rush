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

extern bool igTreeNode_Str(const char *);
extern void igTreePop(void);
extern bool igCombo_Str(const char *, int *, const char *, int);
extern void igTextUnformatted(const char *, const char *);

static const char profile_file[] = "savedata:/valor_rush_profile.cfg";
static const char branches_file[] = "savedata:/valor_rush_branches.cfg";
static RushProfile selected = RUSH_ICEBORNE;
static RushBranches branches = {RUSH_BRANCH_LEGACY, RUSH_BRANCH_LEGACY};
static const char port_file[] = "savedata:/valor_rush_shoryu.cfg";
static bool imported;
static bool loaded, settings_error;

static uint8_t read_setting(const char *path, uint8_t max)
{
    if (!forge_fs_fileExists(path)) return 0;
    uint32_t handle;
    uint8_t value;
    int64_t size;
    if (forge_fs_openFile(path, 1, &handle)) {
        const bool valid = forge_fs_getFileSize(handle, &size) && size >= (int64_t)sizeof value &&
                           forge_fs_readFile(handle, 0, &value, sizeof value) && value <= max;
        forge_fs_closeFile(handle);
        if (valid) return value;
    }
    settings_error = true;
    return 0;
}

static void load_settings(void)
{
    if (loaded || !forge_fs_mountSaveData()) return;
    imported = read_setting(port_file, 1);
    selected = (RushProfile)read_setting(profile_file, RUSH_PROFILE_COUNT - 1);
    const uint8_t value = read_setting(branches_file, 8);
    branches = (RushBranches){(RushBranch)(value % 3), (RushBranch)(value / 3)};
    forge_fs_unmountSaveData();
    loaded = true;
}

RushProfile rush_selected_profile(void)
{
    load_settings();
    return selected;
}

RushBranches rush_selected_branches(void)
{
    load_settings();
    return branches;
}

bool rush_selected_port(void)
{
    load_settings();
    return imported;
}

static bool save_setting(const char *path, uint8_t value)
{
    if (!loaded || !forge_fs_mountSaveData()) return false;
    uint32_t handle;
    bool saved = false;
    if ((forge_fs_fileExists(path) || sdk_create(path, sizeof value) == 0) &&
        forge_fs_openFile(path, 2, &handle)) {
        const uint32_t flush = 1;
        saved = sdk_write(handle, 0, &value, sizeof value, &flush) == 0;
        forge_fs_closeFile(handle);
    }
    if (saved) saved = sdk_commit("savedata") == 0;
    forge_fs_unmountSaveData();
    return saved;
}

static bool branch_combo(const char *label, const char *items, RushBranch *branch)
{
    static const RushBranch options[] = {RUSH_BRANCH_NONE, RUSH_BRANCH_GU, RUSH_BRANCH_LEGACY};
    int choice = *branch == RUSH_BRANCH_LEGACY ? 2 : *branch - RUSH_BRANCH_NONE;
    if (!igCombo_Str(label, &choice, items, -1)) return false;
    *branch = options[choice];
    return true;
}

void forge_onImGuiRender(void)
{
    if (!igTreeNode_Str("英勇片手剑 · 致命连击##ValorPerfectRush")) return;
    int choice = rush_selected_profile();
    if (igCombo_Str("动作值##ValorRushProfile", &choice, "冰原\0曙光\0GU\0", -1)) {
        settings_error = !save_setting(profile_file, (uint8_t)choice);
        if (!settings_error)
            selected = (RushProfile)choice;
    }

    RushBranches next = branches;
    const bool x_changed = branch_combo("X 派生##ValorRushXBranch", "无\0GU\0冰原\0", &next.x);
    const bool a_changed = branch_combo("A 派生##ValorRushABranch", "无\0GU\0曙光\0", &next.a);
    if (x_changed || a_changed) {
        settings_error = !save_setting(branches_file, (uint8_t)(next.x + 3 * next.a));
        if (!settings_error)
            branches = next;
    }
    choice = imported;
    if (igCombo_Str("升龙派生##ValorRushShoryu", &choice, "GU原生\0曙光移植\0", -1)) {
        settings_error = !save_setting(port_file, (uint8_t)choice);
        if (!settings_error) imported = choice;
    }
    igTextUnformatted("A 派生选「曙光」时生效。动作、伤害和判定从下次连击起切换。", 0);
    if (settings_error) igTextUnformatted("致命连击设置读写失败，请重新选择。", 0);
    igTreePop();
}
