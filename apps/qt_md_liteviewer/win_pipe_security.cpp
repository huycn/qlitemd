#include "win_pipe_security.h"

// clang-format off
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// clang-format on

#include <memory>
#include <vector>

namespace {

struct HandleCloser {
  void operator()(HANDLE handle) const {
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
      CloseHandle(handle);
    }
  }
};
using ScopedHandle = std::unique_ptr<void, HandleCloser>;

// TOKEN_USER of |process|, or empty on failure. The SID points into the
// returned buffer.
std::vector<BYTE> ProcessUser(HANDLE process) {
  HANDLE raw_token = nullptr;
  if (!OpenProcessToken(process, TOKEN_QUERY, &raw_token)) {
    return {};
  }
  const ScopedHandle token(raw_token);
  DWORD size = 0;
  GetTokenInformation(token.get(), TokenUser, nullptr, 0, &size);
  if (size == 0) {
    return {};
  }
  std::vector<BYTE> buffer(size);
  if (!GetTokenInformation(token.get(), TokenUser, buffer.data(), size,
                           &size)) {
    return {};
  }
  return buffer;
}

PSID UserSid(std::vector<BYTE>& token_user) {
  return reinterpret_cast<TOKEN_USER*>(token_user.data())->User.Sid;
}

}  // namespace

unsigned long CurrentSessionId() {
  DWORD session = 0;
  if (!ProcessIdToSessionId(GetCurrentProcessId(), &session)) {
    return 0;
  }
  return session;
}

void* OpenPipeIdentifyOnly(const wchar_t* path, unsigned long timeout_ms) {
  constexpr DWORD kFlags =
      FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION;
  // One retry: a busy pipe frees an instance once the server accepts.
  for (int attempt = 0; attempt < 2; ++attempt) {
    HANDLE pipe = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_EXISTING, kFlags, nullptr);
    if (pipe != INVALID_HANDLE_VALUE) {
      return pipe;
    }
    if (GetLastError() != ERROR_PIPE_BUSY ||
        !WaitNamedPipeW(path, static_cast<DWORD>(timeout_ms))) {
      return nullptr;
    }
  }
  return nullptr;
}

void ClosePipe(void* pipe) { HandleCloser()(static_cast<HANDLE>(pipe)); }

bool PipePeerIsCurrentUser(void* pipe, bool peer_is_server) {
  ULONG peer_pid = 0;
  const BOOL found =
      peer_is_server
          ? GetNamedPipeServerProcessId(static_cast<HANDLE>(pipe), &peer_pid)
          : GetNamedPipeClientProcessId(static_cast<HANDLE>(pipe), &peer_pid);
  if (!found || peer_pid == 0) {
    return false;
  }
  // Another user's process usually refuses this open, which also fails
  // closed.
  const ScopedHandle peer(
      OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, peer_pid));
  if (!peer) {
    return false;
  }
  std::vector<BYTE> peer_user = ProcessUser(peer.get());
  std::vector<BYTE> own_user = ProcessUser(GetCurrentProcess());
  if (peer_user.empty() || own_user.empty()) {
    return false;
  }
  return EqualSid(UserSid(peer_user), UserSid(own_user)) != FALSE;
}
