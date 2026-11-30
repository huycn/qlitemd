#ifndef FILE_APPS_QT_MD_LITEVIEWER_WIN_PIPE_SECURITY_H_
#define FILE_APPS_QT_MD_LITEVIEWER_WIN_PIPE_SECURITY_H_

// Win32 helpers for the single-instance pipe. Kept free of Qt so the file
// can be checked with any Windows toolchain. Handles are passed as void*
// (HANDLE) so this header needs no <windows.h>.

// Terminal Services session of this process; 0 when unknown.
unsigned long CurrentSessionId();

// Opens an existing named pipe (\\.\pipe\...) for overlapped read/write at
// SECURITY_IDENTIFICATION level, so the server can learn who connected but
// cannot act as this process. Waits up to |timeout_ms| when all pipe
// instances are busy. Returns null on failure.
void* OpenPipeIdentifyOnly(const wchar_t* path, unsigned long timeout_ms);
void ClosePipe(void* pipe);

// True when the process at the other end of |pipe| runs as the same user as
// this process. |peer_is_server| picks which end that is. Fails closed.
bool PipePeerIsCurrentUser(void* pipe, bool peer_is_server);

#endif  // FILE_APPS_QT_MD_LITEVIEWER_WIN_PIPE_SECURITY_H_
