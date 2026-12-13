#include <windows.h>
#include <wininet.h>
#include <stdio.h>
#include <string.h>
#include "update_notice.h"
#include "update_dialog.h"
#include <wchar.h>

#ifndef UPDATE_FEED_URL
#define UPDATE_FEED_URL L"https://raw.githubusercontent.com/Lancelight/War2Combat-HD/refs/heads/beta/2.0/update.txt"
#endif
#ifndef UPDATE_PREFS
#define UPDATE_PREFS "Software\\War2Combat Remaster\\Beta2"
#endif

/* Published UTF-8 asset: a numeric version on line one, followed by plain text. */
enum { FEED_LIMIT = 8192 };
static char latest[32];
static WCHAR notice[FEED_LIMIT + 128];
static LONG started, pending;
static UINT ready_message;
static UINT_PTR retry_timer;
BOOL sprite_in_match(void);

static int parse_version(const char *text, unsigned parts[3]) {
    for (int i = 0; i < 3; ++i) {
        unsigned value = 0, digits = 0;
        while (*text >= '0' && *text <= '9') {
            if (++digits > 5) return 0;
            value = value * 10 + (*text++ - '0');
        }
        if (!digits || (i < 2 && *text++ != '.')) return 0;
        parts[i] = value;
    }
    return !*text;
}

static BOOL newer(const char *version, const char *previous) {
    unsigned a[3], b[3];
    if (!parse_version(version, a)) return FALSE;
    if (!parse_version(previous, b)) return TRUE;
    for (int i = 0; i < 3; ++i) if (a[i] != b[i]) return a[i] > b[i];
    return FALSE;
}

static BOOL prepare_notice(char *feed, size_t size) {
    if (memchr(feed, 0, size)) return FALSE;
    feed[size] = 0;
    char *notes = strchr(feed, '\n');
    if (!notes) return FALSE;
    *notes++ = 0;
    feed[strcspn(feed, "\r")] = 0;
    if (strncmp(feed, "2.", 2) || !*notes || strlen(feed) >= sizeof(latest) || !newer(feed, REMASTER_VERSION)) return FALSE;
    WCHAR details[FEED_LIMIT + 1];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, notes, -1, details, FEED_LIMIT + 1)) return FALSE;
    strcpy(latest, feed);
    _snwprintf(notice, sizeof(notice)/sizeof(*notice), L"War2Combat Remaster %hs Beta is available.\n\n%ls", latest, details);
    return TRUE;
}

static DWORD WINAPI fetch_update(void *parameter) {
    HWND owner = (HWND)parameter;
    HINTERNET net = InternetOpenW(L"War2Combat Remaster", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!net) return 0;
    DWORD timeout = 5000;
    InternetSetOptionW(net, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionW(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
    HINTERNET req = InternetOpenUrlW(net, UPDATE_FEED_URL, NULL, 0,
        INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_NO_UI, 0);
    BOOL found = FALSE;
    if (req) {
        DWORD status = 0, len = sizeof(status), used = 0, count = 0;
        char feed[FEED_LIMIT + 1];
        if (HttpQueryInfoW(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &len, NULL) && status == 200) {
            while (used <= FEED_LIMIT && InternetReadFile(req, feed + used, sizeof(feed) - used, &count)) {
                if (!count) { found = prepare_notice(feed, used); break; }
                used += count;
            }
        }
        InternetCloseHandle(req);
    }
    InternetCloseHandle(net);
    if (found) {
        InterlockedExchange(&pending, TRUE);
        PostMessageW(owner, ready_message, 0, 0);
    }
    return 0;
}

void update_notice_start(HWND owner) {
    /* Only the beta installation has this channel marker. */
    if (GetFileAttributesA("Graphics\\Beta.txt") == INVALID_FILE_ATTRIBUTES) return;
    if (!owner || InterlockedExchange(&started, TRUE)) return;
    ready_message = RegisterWindowMessageW(L"War2Combat.Remaster.UpdateReady");
    if (!ready_message) return;
    HANDLE thread = CreateThread(NULL, 0, fetch_update, owner, 0, NULL);
    if (thread) CloseHandle(thread);
}

static HANDLE download_process, download_ready;
static INT_PTR CALLBACK update_dialog(HWND dialog, UINT message, WPARAM parameter, LPARAM unused) {
    if (message == WM_INITDIALOG) {
        SetDlgItemTextW(dialog, IDC_UPDATE_TEXT, notice);
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(parameter) == IDC_UPDATE_NOW && !download_process) {
        WCHAR system[MAX_PATH], folder[MAX_PATH], event_name[80], command[MAX_PATH*3+256];
        DWORD length = GetModuleFileNameW(NULL, folder, MAX_PATH);
        WCHAR *slash = length && length < MAX_PATH ? wcsrchr(folder, L'\\') : NULL;
        if (slash && GetSystemDirectoryW(system, MAX_PATH)) {
            *slash = 0;
            _snwprintf(event_name, ARRAYSIZE(event_name), L"Local\\War2Combat.Update.%lu", GetCurrentProcessId());
            download_ready = CreateEventW(NULL, TRUE, FALSE, event_name);
            _snwprintf(command, ARRAYSIZE(command), L"\"%ls\\WindowsPowerShell\\v1.0\\powershell.exe\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"%ls\\Graphics\\update_remaster.ps1\" -GamePid %lu -Version %hs -InstalledVersion %hs", system, folder, GetCurrentProcessId(), latest, REMASTER_VERSION);
            STARTUPINFOW si = {sizeof(si)};
            PROCESS_INFORMATION pi;
            if (download_ready && SetTimer(dialog, 1, 200, NULL) &&
                CreateProcessW(NULL, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, folder, &si, &pi)) {
                CloseHandle(pi.hThread);
                download_process = pi.hProcess;
                EnableWindow(GetDlgItem(dialog, IDC_UPDATE_NOW), FALSE);
                EnableWindow(GetDlgItem(dialog, IDCANCEL), FALSE);
                SetDlgItemTextW(dialog, IDC_UPDATE_TEXT, L"Downloading and checking the update. Combat will close when the download is ready and reopen after installation.");
                return TRUE;
            }
            KillTimer(dialog, 1);
            if (download_ready) CloseHandle(download_ready);
            download_ready = NULL;
        }
        SetDlgItemTextW(dialog, IDC_UPDATE_TEXT, L"Could not start the updater. Choose Update now to retry or use the mod installer.");
        return TRUE;
    }
    if (message == WM_TIMER && download_process) {
        BOOL ready = WaitForSingleObject(download_ready, 0) == WAIT_OBJECT_0;
        if (!ready && WaitForSingleObject(download_process, 0) != WAIT_OBJECT_0) return TRUE;
        KillTimer(dialog, 1);
        CloseHandle(download_ready);
        CloseHandle(download_process);
        download_ready = download_process = NULL;
        if (ready) EndDialog(dialog, IDC_UPDATE_NOW);
        else {
            SetDlgItemTextW(dialog, IDC_UPDATE_TEXT, L"The update could not be downloaded or verified. Combat is still open. Choose Update now to retry or use the mod installer.");
            EnableWindow(GetDlgItem(dialog, IDC_UPDATE_NOW), TRUE);
            EnableWindow(GetDlgItem(dialog, IDCANCEL), TRUE);
        }
        return TRUE;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(parameter) == IDCANCEL)) {
        if (!download_process) EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

/* Claim the version before showing it so another running copy or a restart
   cannot repeat the notice. Only a failed dialog creation releases the claim. */
static void show_once(HWND owner) {
    HANDLE lock = CreateMutexW(NULL, FALSE, L"Local\\War2Combat.Remaster.UpdateNotice");
    if (!lock) return;
    DWORD wait = WaitForSingleObject(lock, 0);
    if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) {
        HKEY key;
        if (RegCreateKeyExA(HKEY_CURRENT_USER, UPDATE_PREFS, 0, NULL, 0,
                KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, &key, NULL) == ERROR_SUCCESS) {
            char seen[32] = "";
            DWORD size = sizeof(seen), type = 0;
            if (RegQueryValueExA(key, "LastNotifiedVersion", NULL, &type, (BYTE *)seen, &size) != ERROR_SUCCESS ||
                type != REG_SZ || size == 0 || seen[size-1] != 0) seen[0] = 0;
            if (newer(latest, seen) && RegSetValueExA(key, "LastNotifiedVersion", 0, REG_SZ,
                    (BYTE *)latest, (DWORD)strlen(latest)+1) == ERROR_SUCCESS) {
                HMODULE module = NULL;
                GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)update_dialog, &module);
                INT_PTR choice = DialogBoxParamW(module, MAKEINTRESOURCEW(IDD_UPDATE), owner, update_dialog, 0);
                if (choice == IDC_UPDATE_NOW) PostMessageW(owner, WM_CLOSE, 0, 0);
                if (choice == -1 || choice == IDC_UPDATE_NOW)
                    RegSetValueExA(key, "LastNotifiedVersion", 0, REG_SZ, (BYTE *)seen, (DWORD)strlen(seen)+1);
            }
            RegCloseKey(key);
        }
        ReleaseMutex(lock);
    }
    CloseHandle(lock);
}

BOOL update_notice_message(HWND owner, UINT message, WPARAM parameter) {
    if (!ready_message || (message != ready_message &&
            !(message == WM_TIMER && retry_timer && parameter == retry_timer))) return FALSE;
    if (InterlockedCompareExchange(&pending, FALSE, FALSE)) {
        if (sprite_in_match() || GetForegroundWindow() != owner) {
            if (!retry_timer) retry_timer = SetTimer(owner, ready_message, 3000, NULL);
            return TRUE;
        }
        if (retry_timer) { KillTimer(owner, retry_timer); retry_timer = 0; }
        InterlockedExchange(&pending, FALSE);
        show_once(owner);
    }
    return TRUE;
}
