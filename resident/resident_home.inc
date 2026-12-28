// Experimental, persistent Mivuu HOME for New 3DS.
// Keep the installed title's dependencies, region and service permissions.
// Only substitute the code layout for this process, never the cached exheader.
#include "home_layout.h"
#include "home_flag.h"
#include "home_titles.h"
static ExHeader_Info residentInfo;

static bool residentFile(const char *path, u32 size, void *dest)
{
    IFile f = {0};
    if (R_FAILED(IFile_Open(&f, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
                            fsMakePath(PATH_ASCII, path), FS_OPEN_READ))) return false;
    u64 n;
    bool ok = R_SUCCEEDED(IFile_GetSize(&f, &n)) && n == size;
    if (ok && dest) ok = R_SUCCEEDED(IFile_Read(&f, &n, dest, size)) && n == size;
    IFile_Close(&f);
    return ok;
}

static void residentStatus(const char *stage, Result rc)
{
    IFile file = {0};
    if (R_FAILED(IFile_Open(&file, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
            fsMakePath(PATH_ASCII, "/3ds/Mivuu/resident-loader.log"), FS_OPEN_CREATE | FS_OPEN_WRITE))) return;
    char record[32];
    memset(record, ' ', sizeof record);
    for (unsigned i = 0; i < 8; ++i)
        record[i] = "0123456789ABCDEF"[((u32)rc >> (28-4*i)) & 15];
    for (unsigned i = 0; stage[i] && i < 22; ++i) record[i+9] = stage[i];
    record[31] = '\n';
    u64 written;
    IFile_Write(&file, &written, record, sizeof record, FS_WRITE_FLUSH);
    IFile_Close(&file);
}

static bool residentEnabled(const ExHeader_Info *info)
{
    if (!mivuuHomeTitle(info->aci.local_caps.title_id) || !isN3DS ||
        !isSdMode || !CONFIG(PATCHGAMES) || MULTICONFIG(AUTOBOOTMODE) != 0)
        return false;
    // Read only. Removing this file in GodMode9 restores Nintendo HOME.
    char flag[sizeof MV_HOME_MAGIC - 1];
    if (!residentFile(MV_HOME_PATH, sizeof flag, flag) || memcmp(flag, MV_HOME_MAGIC, sizeof flag))
        return false;
    residentStatus("checking assets", 0);
    if (!residentFile("/3ds/Mivuu/home.romfs", MV_ASSETS, NULL))
        return false;

    residentInfo = *info;
    ExHeader_CodeSetInfo *c = &residentInfo.sci.codeset_info;
    c->text = (ExHeader_CodeSectionInfo)MV_TEXT;
    c->rodata = (ExHeader_CodeSectionInfo)MV_RO;
    c->data = (ExHeader_CodeSectionInfo)MV_DATA;
    c->bss_size = MV_BSS;
    c->flags.compress_exefs_code = false;
    return true;
}

static Result loadResident(const prog_addrs_t *mapped)
{
    u8 *code = (u8 *)mapped->text_addr;
    if ((mapped->total_size << 12) != MV_SIZE ||
        !residentFile("/3ds/Mivuu/home.bin", MV_SIZE, code)) return -1;
    // Detect partial uploads or a stale applet before starting the process.
    u32 crc = ~0u;
    for (u32 i=0; i<MV_SIZE; i++) {
        crc ^= code[i];
        for (int j=0; j<8; j++) crc = (crc>>1) ^ ((crc&1) ? 0xedb88320u : 0);
    }
    return ~crc == MV_CRC ? 0 : -1;
}
