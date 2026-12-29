#pragma once
// Installed Mivuu 5 themes are pairs of 512x256 tiled RGB565 textures.
// Use only direct children of the existing themes directory.
#define THEME_LOCAL 98
#define LOCAL_ROW 1000
typedef struct {
    char dir[64], name[96], author[64];
    int width[2];
    bool music;
} LocalTheme;
static LocalTheme localThemes[64];
static int installedCount;
static char themeDir[64];
static bool themeMusic=true;
static bool safeThemeDir(const char *name)
{
    return name[0] && name[0]!='.' && strlen(name)<sizeof themeDir && !strpbrk(name,"/:\\\r\n");
}
static int themeIndex(void)
{
    for (int i=0;i<installedCount;i++) if (!strcmp(themeDir,localThemes[i].dir)) return i;
    return -1;
}
static void scanThemes(void)
{
    DIR *d=opendir(ROOT "/themes");
    if (!d) return;
    struct dirent *entry;
    while (installedCount<64 && (entry=readdir(d))) {
        if (!safeThemeDir(entry->d_name)) continue;
        char path[128], line[256];
        snprintf(path,sizeof path,ROOT "/themes/%.63s/theme.txt",entry->d_name);
        FILE *f=fopen(path,"r");
        if (!f) continue;
        LocalTheme t={.width={400,320}};
        strcpy(t.dir,entry->d_name);
        while (fgets(line,sizeof line,f)) {
            line[strcspn(line,"\r\n")]=0;
            if (!strncmp(line,"name=",5)) snprintf(t.name,sizeof t.name,"%.95s",line+5);
            if (!strncmp(line,"author=",7)) snprintf(t.author,sizeof t.author,"%.63s",line+7);
            if (!strncmp(line,"music=",6)) t.music=atoi(line+6)==1;
            if (!strncmp(line,"top=",4)) t.width[0]=atoi(line+4);
            if (!strncmp(line,"bottom=",7)) t.width[1]=atoi(line+7);
        }
        fclose(f);
        if (t.name[0]) localThemes[installedCount++]=t;
    }
    closedir(d);
}
static void *loadThemePair(const char *dir)
{
    const size_t bytes=512*256*2;
    u8 *pair=malloc(2*bytes);
    if (!pair) return NULL;
    for (int i=0;i<2;i++) {
        char path[128];
        snprintf(path,sizeof path,ROOT "/themes/%.63s/%s.565",dir,i?"bottom":"top");
        FILE *f=fopen(path,"rb");
        bool ok=f && fread(pair+bytes*i,1,bytes,f)==bytes;
        if (f) fclose(f);
        if (!ok) { free(pair); return NULL; }
    }
    return pair;
}
