#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "rush_settings.c"
static int stored=-1,change=-1,seen,fail;
int forge_fs_mountSaveData(void){return 1;}
void forge_fs_unmountSaveData(void){}
int forge_fs_fileExists(const char *path){return path!=port_file || stored>=0;}
int forge_fs_openFile(const char *path,int mode,uint32_t *h){
    *h=path==port_file?3:path==profile_file?1:2;
    return 1;
}
int forge_fs_closeFile(uint32_t h){return 1;}
int forge_fs_getFileSize(uint32_t h,int64_t *size){*size=1;return 1;}
int forge_fs_readFile(uint32_t h,int64_t o,void *v,uint32_t n){
    *(uint8_t*)v=h==3?stored:h==1?2:1;
    return 1;
}
uint32_t sdk_create(const char *p,int64_t n){assert(p==port_file && n==1);return 0;}
uint32_t sdk_write(uint32_t h,int64_t o,const void *v,uint32_t n,const uint32_t *f){
    assert(h==3 && n==1 && *f==1);
    if(fail)return 1;
    stored=*(const uint8_t*)v;return 0;
}
uint32_t sdk_commit(const char *s){return strcmp(s,"savedata");}
bool igTreeNode_Str(const char *s){return true;}
void igTreePop(void){}
void igTextUnformatted(const char *s,const char *e){}
bool igCombo_Str(const char *l,int *c,const char *items,int n){
    if(!strstr(l,"##ValorRushShoryu"))return false;
    assert(!strcmp(items,"GU原生") && !strcmp(items+strlen(items)+1,"曙光移植"));
    seen++;
    if(change<0)return false;
    *c=change;return true;
}
int main(void){
    forge_onImGuiRender();
    assert(seen && !rush_selected_port() && stored==-1);
    change=1;forge_onImGuiRender();assert(stored==1);
    imported=false;loaded=false;assert(rush_selected_port());
    fail=1;change=0;forge_onImGuiRender();assert(settings_error && rush_selected_port());
    fail=0;forge_onImGuiRender();assert(!rush_selected_port() && stored==0);
    stored=9;loaded=false;assert(!rush_selected_port() && settings_error);
    assert(rush_selected_profile()==RUSH_GU && branches.x==1 && branches.a==0);
    puts("PASS menu default, toggle, reload, isolation and invalid settings");
}
