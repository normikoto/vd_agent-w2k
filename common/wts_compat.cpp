/*
   This program is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation; either version 2 of
   the License, or (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "vdcommon.h"
#include "wts_compat.h"

#include <wchar.h>
#include <wtsapi32.h>
#include <tlhelp32.h>

typedef DWORD (WINAPI *PFN_WTSGetActiveConsoleSessionId)(void);
typedef BOOL (WINAPI *PFN_WTSQuerySessionInformationW)(HANDLE, DWORD, WTS_INFO_CLASS,
                                                         LPWSTR *, DWORD *);
typedef void (WINAPI *PFN_WTSFreeMemory)(PVOID);
typedef BOOL (WINAPI *PFN_WTSQueryUserToken)(ULONG, PHANDLE);
typedef BOOL (WINAPI *PFN_WTSRegisterSessionNotification)(HWND, DWORD);
typedef BOOL (WINAPI *PFN_WTSUnRegisterSessionNotification)(HWND);

/*
 * Loads wtsapi32.dll from the system directory once and keeps it loaded.
 * Concurrent first calls may each call LoadLibrary, which is harmless: the
 * module is reference counted and the same handle is returned.
 */
static HMODULE wtsapi32_module()
{
    static HMODULE module = NULL;
    static bool tried = false;

    if (!tried) {
        WCHAR path[MAX_PATH];
        UINT len = GetSystemDirectoryW(path, MAX_PATH);
        if (len > 0 && len + wcslen(L"\\wtsapi32.dll") < MAX_PATH) {
            lstrcatW(path, L"\\wtsapi32.dll");
            module = LoadLibraryW(path);
        }
        tried = true;
    }
    return module;
}

static FARPROC wtsapi32_function(const char *name)
{
    HMODULE module = wtsapi32_module();
    return module ? GetProcAddress(module, name) : NULL;
}

DWORD vd_get_active_console_session_id()
{
    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    PFN_WTSGetActiveConsoleSessionId func = kernel32 ?
        (PFN_WTSGetActiveConsoleSessionId)GetProcAddress(kernel32,
                                                         "WTSGetActiveConsoleSessionId") :
        NULL;

    if (!func) {
        // Windows 2000: no Fast User Switching, the console is session 0
        return 0;
    }
    return func();
}

bool vd_query_session_connect_state(DWORD session_id, int *state)
{
    PFN_WTSQuerySessionInformationW query =
        (PFN_WTSQuerySessionInformationW)wtsapi32_function("WTSQuerySessionInformationW");
    PFN_WTSFreeMemory free_memory = (PFN_WTSFreeMemory)wtsapi32_function("WTSFreeMemory");
    LPWSTR buffer = NULL;
    DWORD bytes = 0;

    if (!query || !free_memory) {
        return false;
    }
    if (!query(WTS_CURRENT_SERVER_HANDLE, session_id, WTSConnectState, &buffer, &bytes)) {
        return false;
    }
    bool ok = buffer && bytes >= sizeof(INT);
    if (ok) {
        *state = *(INT *)buffer;
    }
    free_memory(buffer);
    return ok;
}

/*
 * Gets a primary token for the user that owns an explorer.exe process in
 * session_id. Used where WTSQueryUserToken does not exist.
 */
static BOOL query_explorer_token(DWORD session_id, HANDLE *token)
{
    PROCESSENTRY32W entry;
    DWORD explorer_pid = 0;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return FALSE;
    }
    ZeroMemory(&entry, sizeof(entry));
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snap, &entry)) {
        do {
            DWORD process_session_id;
            if (lstrcmpiW(entry.szExeFile, L"explorer.exe") == 0 &&
                ProcessIdToSessionId(entry.th32ProcessID, &process_session_id) &&
                process_session_id == session_id) {
                explorer_pid = entry.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &entry));
    }
    CloseHandle(snap);
    if (explorer_pid == 0) {
        SetLastError(ERROR_NO_TOKEN);
        return FALSE;
    }

    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, explorer_pid);
    if (!process) {
        return FALSE;
    }
    HANDLE process_token;
    BOOL ret = OpenProcessToken(process, TOKEN_DUPLICATE | TOKEN_QUERY, &process_token);
    CloseHandle(process);
    if (!ret) {
        return FALSE;
    }
    // WTSQueryUserToken returns a primary token, so do the same
    HANDLE user_token;
    ret = DuplicateTokenEx(process_token, MAXIMUM_ALLOWED, NULL, SecurityImpersonation,
                           TokenPrimary, &user_token);
    CloseHandle(process_token);
    if (ret) {
        *token = user_token;
    }
    return ret;
}

BOOL vd_query_user_token(DWORD session_id, HANDLE *token)
{
    PFN_WTSQueryUserToken func = (PFN_WTSQueryUserToken)wtsapi32_function("WTSQueryUserToken");

    if (func) {
        return func(session_id, token);
    }
    return query_explorer_token(session_id, token);
}

BOOL vd_register_session_notification(HWND hwnd, DWORD flags)
{
    PFN_WTSRegisterSessionNotification func =
        (PFN_WTSRegisterSessionNotification)wtsapi32_function("WTSRegisterSessionNotification");

    if (!func) {
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }
    return func(hwnd, flags);
}

void vd_unregister_session_notification(HWND hwnd)
{
    PFN_WTSUnRegisterSessionNotification func =
        (PFN_WTSUnRegisterSessionNotification)
        wtsapi32_function("WTSUnRegisterSessionNotification");

    if (func) {
        func(hwnd);
    }
}
