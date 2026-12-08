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

#ifndef _H_WTS_COMPAT
#define _H_WTS_COMPAT

#include <windows.h>

/*
 * Wrappers for the session APIs that Windows 2000 does not have
 * (WTSGetActiveConsoleSessionId, WTSQueryUserToken and the session
 * notifications are Windows XP and later).
 *
 * The functions are looked up at run time, so the binaries neither import
 * them nor link to wtsapi32.dll. Each wrapper documents what it does when
 * the function is missing. Windows 2000 has no Fast User Switching, so the
 * console is always session 0 and is always connected.
 */

/* Like WTSGetActiveConsoleSessionId(); returns 0 if it is not available. */
DWORD vd_get_active_console_session_id();

/*
 * Gets the connect state (a WTS_CONNECTSTATE_CLASS value) of session_id.
 * Returns false if it cannot be queried, leaving *state unchanged.
 */
bool vd_query_session_connect_state(DWORD session_id, int *state);

/*
 * Like WTSQueryUserToken(): gets a primary token for the user logged on in
 * session_id. Without WTSQueryUserToken, the token of an explorer.exe
 * process running in that session is used instead; this fails with
 * ERROR_NO_TOKEN if nobody is logged on. The caller must be LocalSystem.
 */
BOOL vd_query_user_token(DWORD session_id, HANDLE *token);

/*
 * Like WTSRegisterSessionNotification(). Returns FALSE with
 * ERROR_CALL_NOT_IMPLEMENTED if session notifications are not available.
 */
BOOL vd_register_session_notification(HWND hwnd, DWORD flags);

/* Like WTSUnRegisterSessionNotification(); does nothing if not available. */
void vd_unregister_session_notification(HWND hwnd);

#endif
