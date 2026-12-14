/* Optional stock Extended Rumble bridge. Read the existing Forge hook target,
 * never install another hook or change plugin code/settings. */
static void rush_rumble(void)
{
    unsigned preset;
    switch (rush.stage) {
    case RUSH_ENTRY_SLASH: case RUSH_FIRST: case RUSH_SECOND:
    case RUSH_THRUST: case RUSH_JUMPING_SLASH: preset=25; break;
    case RUSH_PLUNGING_THRUST: preset=9; break;
    case RUSH_LATCH_AND_EJECT: case RUSH_FALLING_BASH: preset=20; break;
    default: return;
    }
    const uintptr_t site=0x4f08a0;
    if (read32(site)!=0xe51ff004) return;
    const uintptr_t dest=read32(site+4);
    if (dest<0x3000000 || dest>=0x10000000 || (dest&0xffff)!=0xaf44) return;
    const uintptr_t base=dest-0x1af44;
    if (read32(dest)!=0xe92d500f || read32(dest+16)!=0xeb000841 ||
        read32(base+0x10)!=0x304f524e || read32(base+0x18)!=0x2f000 ||
        read32(base+0x40)!=0x548d97e8 || read32(base+0x44)!=0xc5791304 ||
        read32(base+0xf7e4)!=0xe92d48f0 || read32(base+0x10754)!=0xebffde60 ||
        read32(base+0x373ec)!=0x200000 || !read8(base+0x373f8)) return;
    extern uint64_t nnosGetSystemTick(void);
    typedef unsigned (*Submit)(uintptr_t,unsigned,uint64_t,const uint32_t *);
    // Stock weapon hit event: kind, preset, priority, scale, relative weapon vtable.
    const unsigned priority=preset==25 ? 1 : (preset==9 ? 2 : 3);
    const uint32_t event[2]={10u | (preset<<8) | (priority<<16) | (100u<<24),
                             SNS_VTABLE-0x200000u};
    const uint64_t tick=nnosGetSystemTick();

    unsigned ok=((Submit)(base+0xf7e4))(actor,1,tick,event);
    forge_log(1,"[valor-rush] rumble preset %u accepted %u",preset,ok);
}




