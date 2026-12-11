#include "process.hpp"
// clang-format off
#include <windows.h>
// clang-format on
#include <TlHelp32.h>
#include <cstring>
#include <vector>
#include <stdexcept>

namespace TinyProcessLib {

Process::Data::Data() noexcept : id(0), handle(NULL) {}

// Simple HANDLE wrapper to close it automatically from the destructor.
class Handle {
public:
  Handle() noexcept : handle(INVALID_HANDLE_VALUE) {}
  ~Handle() noexcept {
    close();
  }
  void close() noexcept {
    if(handle != INVALID_HANDLE_VALUE)
      CloseHandle(handle);
  }
  HANDLE detach() noexcept {
    HANDLE old_handle = handle;
    handle = INVALID_HANDLE_VALUE;
    return old_handle;
  }
  operator HANDLE() const noexcept { return handle; }
  HANDLE *operator&() noexcept { return &handle; }

private:
  HANDLE handle;
};

//Based on the discussion thread: https://www.reddit.com/r/cpp/comments/3vpjqg/a_new_platform_independent_process_library_for_c11/cxq1wsj
std::mutex create_process_mutex;

// ---------------------------------------------------------------------------
// A job object that kills everything in it when the last handle closes.
//
// Every other shutdown path in this program runs INSIDE the manager: send
// "quit", close the pipes, TerminateProcess, sweep the children. None of it
// runs if the manager is gone -- a crash, a taskkill, or an exit that misses an
// engine leaves that engine running and burning CPU, sometimes for hours.
//
// JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE moves the guarantee into the kernel: when
// the manager dies, however it dies, its handle to the job closes and Windows
// terminates every process in the job, to any depth. Nothing in user space has
// to be alive for that to happen.
//
// A null return means jobs are unavailable; process creation carries on exactly
// as before, so this can only ever add a guarantee, never remove one.
static HANDLE bsgEngineJob() noexcept {
  static HANDLE job = []() -> HANDLE {
    HANDLE h = CreateJobObject(nullptr, nullptr);
    if(!h)
      return nullptr;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
    ZeroMemory(&li, sizeof(li));
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if(!SetInformationJobObject(h, JobObjectExtendedLimitInformation, &li, sizeof(li))) {
      CloseHandle(h);
      return nullptr;
    }
    return h;
  }();
  return job;
}

/// Banksia: one argument as CommandLineToArgvW / the C runtime read it back. The
/// arguments were joined with bare spaces, so one holding a space (a wrapper's script under
/// "C:\Program Files", an engine name for --name) became two, unlike macOS and Linux, where each
/// is one argv entry
static Process::string_type quoteArgument(const Process::string_type &a) {
  using C = Process::string_type::value_type;
  const C special[] = {C(' '), C('\t'), C('\n'), C('\v'), C('"'), C(0)};
  if(!a.empty() && a.find_first_of(special) == Process::string_type::npos)
    return a;
  Process::string_type out(1, C('"'));
  size_t backslashes = 0;
  for(auto c : a) {
    if(c == C('\\')) {
      backslashes++;
      continue;
    }
    /// backslashes before a quote are doubled, the quote escaped; elsewhere they stay as they are
    out.append(c == C('"') ? backslashes * 2 + 1 : backslashes, C('\\'));
    backslashes = 0;
    out += c;
  }
  out.append(backslashes * 2, C('\\'));
  out += C('"');
  return out;
}

Process::id_type Process::open(const std::vector<string_type> &arguments, const string_type &path, const environment_type *environment) noexcept {
  string_type command;
  for(auto &argument : arguments)
#ifdef UNICODE
    command += (command.empty() ? L"" : L" ") + quoteArgument(argument);
#else
    command += (command.empty() ? "" : " ") + quoteArgument(argument);
#endif
  return open(command, path, environment);
}

//Based on the example at https://msdn.microsoft.com/en-us/library/windows/desktop/ms682499(v=vs.85).aspx.
Process::id_type Process::open(const string_type &command, const string_type &path, const environment_type *environment) noexcept {
  if(open_stdin)
    stdin_fd = std::unique_ptr<fd_type>(new fd_type(NULL));
  if(read_stdout)
    stdout_fd = std::unique_ptr<fd_type>(new fd_type(NULL));
  if(read_stderr)
    stderr_fd = std::unique_ptr<fd_type>(new fd_type(NULL));

  Handle stdin_rd_p;
  Handle stdin_wr_p;
  Handle stdout_rd_p;
  Handle stdout_wr_p;
  Handle stderr_rd_p;
  Handle stderr_wr_p;

  SECURITY_ATTRIBUTES security_attributes;

  security_attributes.nLength = sizeof(SECURITY_ATTRIBUTES);
  security_attributes.bInheritHandle = TRUE;
  security_attributes.lpSecurityDescriptor = nullptr;

  std::lock_guard<std::mutex> lock(create_process_mutex);
  if(stdin_fd) {
    if(!CreatePipe(&stdin_rd_p, &stdin_wr_p, &security_attributes, 0)
            || !SetHandleInformation(stdin_wr_p, HANDLE_FLAG_INHERIT, 0)
            )
      return 0;
  }
  if(stdout_fd) {
    if(!CreatePipe(&stdout_rd_p, &stdout_wr_p, &security_attributes, 0)
            || !SetHandleInformation(stdout_rd_p, HANDLE_FLAG_INHERIT, 0)
            ) {
      return 0;
    }
  }
  if(stderr_fd) {
    if(!CreatePipe(&stderr_rd_p, &stderr_wr_p, &security_attributes, 0)
            || !SetHandleInformation(stderr_rd_p, HANDLE_FLAG_INHERIT, 0)
            ) {
      return 0;
    }
  }

  /// Banksia: stderr not read is the NUL device, not no handle at all. With none,
  /// a child whose stderr is invalid fails as soon as it uses it: a Python engine dies starting a
  /// subprocess ("OSError: [WinError 6] The handle is invalid"); a console gives such programs
  /// a handle
  if(!stderr_fd && (stdin_fd || stdout_fd))
    *(&stderr_wr_p) = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &security_attributes,
                                  OPEN_EXISTING, 0, nullptr);

  PROCESS_INFORMATION process_info;
  STARTUPINFO startup_info;

  ZeroMemory(&process_info, sizeof(PROCESS_INFORMATION));

  ZeroMemory(&startup_info, sizeof(STARTUPINFO));
  startup_info.cb = sizeof(STARTUPINFO);
  startup_info.hStdInput = stdin_rd_p;
  startup_info.hStdOutput = stdout_wr_p;
  startup_info.hStdError = stderr_wr_p;
  if(stdin_fd || stdout_fd || stderr_fd)
    startup_info.dwFlags |= STARTF_USESTDHANDLES;

  auto process_command = command;
#ifdef MSYS_PROCESS_USE_SH
  size_t pos = 0;
  while((pos = process_command.find('\\', pos)) != string_type::npos) {
    process_command.replace(pos, 1, "\\\\\\\\");
    pos += 4;
  }
  pos = 0;
  while((pos = process_command.find('\"', pos)) != string_type::npos) {
    process_command.replace(pos, 1, "\\\"");
    pos += 2;
  }
  process_command.insert(0, "sh -c \"");
  process_command += "\"";
#endif

  string_type environment_str;
  if(environment) {
#ifdef UNICODE
    for(const auto &e : *environment)
      environment_str += e.first + L'=' + e.second + L'\0';
    environment_str += L'\0';
#else
    for(const auto &e : *environment)
      environment_str += e.first + '=' + e.second + '\0';
    environment_str += '\0';
#endif
  }
  // CREATE_SUSPENDED so the child can be put in the job before it runs its
  // first instruction. Assigning afterwards leaves a window in which the child
  // could spawn a helper that escapes the job -- which is precisely the case
  // that leaks NN backends and launcher-style engines.
  DWORD creationFlags = stdin_fd || stdout_fd || stderr_fd ? (CREATE_NEW_PROCESS_GROUP|CREATE_NO_WINDOW) : 0;
  creationFlags |= CREATE_SUSPENDED;

  // Hand the child its three pipe ends and nothing else.
  //
  // bInheritHandles must be TRUE for the pipes, and on its own that passes on
  // EVERY inheritable handle in this process -- and files the C runtime opens
  // (fopen, std::ofstream) are inheritable. An engine started while the manager
  // was writing its resume file kept that file open for as long as the engine
  // ran, and every later save failed with a sharing violation (Windows error
  // 32) for seconds at a time: 2-12 "cannot move ... into place" per small
  // tournament at concurrency 4, measured. It is also why the same
  // tournament at concurrency 1 had never failed. PROC_THREAD_ATTRIBUTE_HANDLE_LIST
  // limits inheritance to the handles listed.
  STARTUPINFOEX startup_info_ex;
  ZeroMemory(&startup_info_ex, sizeof(startup_info_ex));
  startup_info_ex.StartupInfo = startup_info;
  startup_info_ex.StartupInfo.cb = sizeof(startup_info_ex);

  HANDLE inherited[3];
  DWORD inheritedCnt = 0;
  for(HANDLE h : {static_cast<HANDLE>(stdin_rd_p), static_cast<HANDLE>(stdout_wr_p), static_cast<HANDLE>(stderr_wr_p)}) {
    if(h != INVALID_HANDLE_VALUE && h != NULL)
      inherited[inheritedCnt++] = h;
  }

  std::vector<char> attributeBuffer;
  LPPROC_THREAD_ATTRIBUTE_LIST attributeList = nullptr;
  if(inheritedCnt > 0 && !config.inherit_file_descriptors) {
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    attributeBuffer.resize(size);
    attributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeBuffer.data());
    const bool initialized = size > 0 && InitializeProcThreadAttributeList(attributeList, 1, 0, &size);
    if(initialized && UpdateProcThreadAttribute(attributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited,
                                                inheritedCnt * sizeof(HANDLE), nullptr, nullptr)) {
      startup_info_ex.lpAttributeList = attributeList;
      creationFlags |= EXTENDED_STARTUPINFO_PRESENT;
    } else {
      // Not fatal: fall back to inheriting everything, as before.
      if(initialized)
        DeleteProcThreadAttributeList(attributeList);
      attributeList = nullptr;
    }
  }

  // Never let Windows show a system error box for a program we start. A program for another machine type (an ARM64 build
  // beside the x64 one), one that needs a missing DLL (texel64cl: msmpi.dll) or was linked
  // against another C++ runtime ("Entry Point Not Found") made Windows show a modal box and wait
  // for a click: CreateProcess itself waits for the machine-type box, the child's loader for the
  // DLL ones. Engine detection, a game or a tournament then froze, often with the box hidden
  // behind other windows. With SEM_FAILCRITICALERRORS CreateProcess fails instead (the reason is
  // kept in data.open_error), and the child, which inherits the process's error mode, exits at
  // once with an NTSTATUS code (0xC0000135, 0xC0000139...) that the caller reports. The thread's
  // mode covers this call; the process's is what the child inherits (set once, never cleared:
  // it only turns those boxes into failed calls in this program too).
  static const bool errorModeSet = [] {
    SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS);
    return true;
  }();
  (void)errorModeSet;
  DWORD oldThreadErrorMode = 0;
  const bool threadErrorModeSet = SetThreadErrorMode(SEM_FAILCRITICALERRORS, &oldThreadErrorMode);

  BOOL bSuccess = CreateProcess(nullptr, process_command.empty() ? nullptr : &process_command[0], nullptr, nullptr,
                                stdin_fd || stdout_fd || stderr_fd || config.inherit_file_descriptors, // Cannot be false when stdout, stderr or stdin is used
                                creationFlags,
                                environment_str.empty() ? nullptr : &environment_str[0],
                                path.empty() ? nullptr : path.c_str(),
                                attributeList ? &startup_info_ex.StartupInfo : &startup_info, &process_info);

  const DWORD createError = bSuccess ? 0 : GetLastError();
  if(threadErrorModeSet)
    SetThreadErrorMode(oldThreadErrorMode, nullptr);

  if(attributeList)
    DeleteProcThreadAttributeList(attributeList);

  if(!bSuccess) {
    data.open_error = createError;
    return 0;
  }

  if(HANDLE job = bsgEngineJob())
    AssignProcessToJobObject(job, process_info.hProcess);

  ResumeThread(process_info.hThread);
  CloseHandle(process_info.hThread);

  if(stdin_fd)
    *stdin_fd = stdin_wr_p.detach();
  if(stdout_fd)
    *stdout_fd = stdout_rd_p.detach();
  if(stderr_fd)
    *stderr_fd = stderr_rd_p.detach();

  closed = false;
  data.id = process_info.dwProcessId;
  data.handle = process_info.hProcess;
  return process_info.dwProcessId;
}

void Process::async_read() noexcept {
  if(data.id == 0)
    return;

  if(stdout_fd) {
    stdout_thread = std::thread([this]() {
      DWORD n;
      std::unique_ptr<char[]> buffer(new char[config.buffer_size]);
      for(;;) {
        BOOL bSuccess = ReadFile(*stdout_fd, static_cast<CHAR *>(buffer.get()), static_cast<DWORD>(config.buffer_size), &n, nullptr);
        if(!bSuccess || n == 0)
          break;
        read_stdout(buffer.get(), static_cast<size_t>(n));
      }
    });
  }
  if(stderr_fd) {
    stderr_thread = std::thread([this]() {
      DWORD n;
      std::unique_ptr<char[]> buffer(new char[config.buffer_size]);
      for(;;) {
        BOOL bSuccess = ReadFile(*stderr_fd, static_cast<CHAR *>(buffer.get()), static_cast<DWORD>(config.buffer_size), &n, nullptr);
        if(!bSuccess || n == 0)
          break;
        read_stderr(buffer.get(), static_cast<size_t>(n));
      }
    });
  }
}

int Process::get_exit_status() noexcept {
  if(data.id == 0)
    return -1;

  DWORD exit_status;
  WaitForSingleObject(data.handle, INFINITE);
  if(!GetExitCodeProcess(data.handle, &exit_status))
    exit_status = -1;
  {
    std::lock_guard<std::mutex> lock(close_mutex);
    CloseHandle(data.handle);
    closed = true;
  }
  close_fds();

  return static_cast<int>(exit_status);
}

int Process::get_term_signal() const noexcept {
  return 0;
}

bool Process::try_get_exit_status(int &exit_status) noexcept {
  if(data.id == 0)
    return false;

  DWORD wait_status = WaitForSingleObject(data.handle, 0);

  if(wait_status == WAIT_TIMEOUT)
    return false;

  DWORD exit_status_win;
  if(!GetExitCodeProcess(data.handle, &exit_status_win))
    exit_status_win = -1;
  {
    std::lock_guard<std::mutex> lock(close_mutex);
    CloseHandle(data.handle);
    closed = true;
  }
  close_fds();

  exit_status = static_cast<int>(exit_status_win);
  return true;
}

void Process::close_fds() noexcept {
  if(stdout_thread.joinable())
    stdout_thread.join();
  if(stderr_thread.joinable())
    stderr_thread.join();

  if(stdin_fd)
    close_stdin();
  if(stdout_fd) {
    if(*stdout_fd != NULL)
      CloseHandle(*stdout_fd);
    stdout_fd.reset();
  }
  if(stderr_fd) {
    if(*stderr_fd != NULL)
      CloseHandle(*stderr_fd);
    stderr_fd.reset();
  }
}

bool Process::write(const char *bytes, size_t n) {
  if(!open_stdin)
    throw std::invalid_argument("Can't write to an unopened stdin pipe. Please set open_stdin=true when constructing the process.");

  std::lock_guard<std::mutex> lock(stdin_mutex);
  if(stdin_fd) {
    DWORD written;
    BOOL bSuccess = WriteFile(*stdin_fd, bytes, static_cast<DWORD>(n), &written, nullptr);
    if(!bSuccess || written == 0) {
      return false;
    }
    else {
      return true;
    }
  }
  return false;
}

void Process::close_stdin() noexcept {
  std::lock_guard<std::mutex> lock(stdin_mutex);
  if(stdin_fd) {
    if(*stdin_fd != NULL)
      CloseHandle(*stdin_fd);
    stdin_fd.reset();
  }
}


//Based on http://stackoverflow.com/a/1173396
void Process::kill(bool /*force*/) noexcept {
  std::lock_guard<std::mutex> lock(close_mutex);
  if(data.id > 0 && !closed) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if(snapshot) {
      PROCESSENTRY32 process;
      ZeroMemory(&process, sizeof(process));
      process.dwSize = sizeof(process);
      if(Process32First(snapshot, &process)) {
        do {
          if(process.th32ParentProcessID == data.id) {
            HANDLE process_handle = OpenProcess(PROCESS_TERMINATE, FALSE, process.th32ProcessID);
            if(process_handle) {
              TerminateProcess(process_handle, 2);
              CloseHandle(process_handle);
            }
          }
        } while(Process32Next(snapshot, &process));
      }
      CloseHandle(snapshot);
    }
    TerminateProcess(data.handle, 2);
  }
}

//Based on http://stackoverflow.com/a/1173396
void Process::kill(id_type id, bool /*force*/) noexcept {
  if(id == 0)
    return;

  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if(snapshot) {
    PROCESSENTRY32 process;
    ZeroMemory(&process, sizeof(process));
    process.dwSize = sizeof(process);
    if(Process32First(snapshot, &process)) {
      do {
        if(process.th32ParentProcessID == id) {
          HANDLE process_handle = OpenProcess(PROCESS_TERMINATE, FALSE, process.th32ProcessID);
          if(process_handle) {
            TerminateProcess(process_handle, 2);
            CloseHandle(process_handle);
          }
        }
      } while(Process32Next(snapshot, &process));
    }
    CloseHandle(snapshot);
  }
  HANDLE process_handle = OpenProcess(PROCESS_TERMINATE, FALSE, id);
  if(process_handle)
    TerminateProcess(process_handle, 2);
}

} // namespace TinyProcessLib
