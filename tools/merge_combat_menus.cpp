// Build with the Unicode Win32 StormLib SDK. The installer passes a temporary
// copy of the player's patch so a failed merge cannot change the installation.
#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <string.h>
#include "StormLib.h"

struct Menu {
    const char *name;
    const char *stock_sha256;
};

static const Menu menus[] = {
    {"rez\\gamemenu.bin", "fba2defb6ce85473b3c4b87574827f423c581bf5e3fbfae39c1ff8a4ae551afc"},
    {"rez\\bgamemnu.bin", "84e453cc8c24e665e0186f44d586be600c918d617a728d1e25007bbbe1ff38eb"}
};

struct Record {
    BYTE bytes[4096];
    DWORD size;
};

static bool read_record(HANDLE archive, const char *name, Record &record) {
    HANDLE file;
    if (!SFileOpenFileEx(archive, name, SFILE_OPEN_FROM_MPQ, &file)) return false;
    DWORD count = 0;
    record.size = SFileGetFileSize(file, NULL);
    bool ok = record.size > 0 && record.size <= sizeof(record.bytes) &&
        SFileReadFile(file, record.bytes, record.size, &count, NULL) && count == record.size;
    SFileCloseFile(file);
    return ok;
}

static bool is_stock(const Record &record, const Menu &menu) {
    BYTE digest[32];
    DWORD size = sizeof(digest);
    if (!CryptHashCertificate(0, CALG_SHA_256, 0, record.bytes, record.size, digest, &size)) return false;
    char hex[65];
    for (DWORD i = 0; i < size; ++i) sprintf(hex + 2*i, "%02x", digest[i]);
    return strcmp(hex, menu.stock_sha256) == 0;
}

static bool merge(HANDLE patch, HANDLE data, HANDLE mod, const Menu &menu) {
    Record current, replacement;
    HANDLE source = patch;
    if (!SFileHasFile(patch, menu.name)) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) return false;
        source = data;
    }
    if (!read_record(source, menu.name, current) || !read_record(mod, menu.name, replacement)) return false;
    if (current.size == replacement.size && !memcmp(current.bytes, replacement.bytes, current.size)) return true;
    if (!is_stock(current, menu)) {
        fprintf(stderr, "Unrecognized existing menu: %s\n", menu.name);
        return false;
    }
    HANDLE file;
    // The original Combat Storm reader supports uncompressed menu records.
    DWORD flags = MPQ_FILE_REPLACEEXISTING;
    if (!SFileCreateFile(patch, menu.name, 0, replacement.size, 0, flags, &file)) {
        if (GetLastError() != ERROR_DISK_FULL) return false;
        DWORD slots = SFileGetMaxFileCount(patch);
        if (!slots || !SFileSetMaxFileCount(patch, slots * 2) ||
            !SFileCreateFile(patch, menu.name, 0, replacement.size, 0, flags, &file)) return false;
    }
    bool wrote = SFileWriteFile(file, replacement.bytes, replacement.size, 0);
    return SFileFinishFile(file) && wrote;
}

int wmain(int argc, wchar_t **argv) {
    if (argc != 4) return 1;
    HANDLE patch = NULL, data = NULL, mod = NULL;
    bool opened = SFileOpenArchive(argv[1], 0, 0, &patch);
    if (!opened && GetFileAttributesW(argv[1]) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND)
        opened = SFileCreateArchive(argv[1], MPQ_CREATE_ARCHIVE_V1, 8, &patch);
    bool ok = opened &&
        SFileOpenArchive(argv[2], 0, MPQ_OPEN_READ_ONLY, &data) &&
        SFileOpenArchive(argv[3], 0, MPQ_OPEN_READ_ONLY, &mod);
    for (const Menu &menu : menus) {
        if (ok) ok = merge(patch, data, mod, menu);
    }
    if (!ok) fprintf(stderr, "Unable to prepare Combat menus (error %lu).\n", GetLastError());
    if (mod) SFileCloseArchive(mod);
    if (data) SFileCloseArchive(data);
    if (patch && !SFileCloseArchive(patch)) ok = false;
    return ok ? 0 : 1;
}
