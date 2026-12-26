#include "process.hpp"

#include <thread>
#include <algorithm>
#include <bitset>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <set>
#include <signal.h>
#include <stdexcept>
#include <unistd.h>
#include <cerrno>

/// Parent-death guarantee. Windows has job objects (see process_win.cpp); Unix
/// has nothing portable, so each platform gets its own mechanism below.
///
/// Either macro may be predefined to force a path, which is how the Linux
/// branch gets compiled from a Mac -- see tests/check-linux-path.sh. Without
/// that, the half of this file that no developer here can build is also the
/// half nobody would notice breaking.
#if !defined(TINY_PROCESS_PDEATH_PRCTL) && !defined(TINY_PROCESS_PDEATH_REAPER)
#if defined(__linux__)
#define TINY_PROCESS_PDEATH_PRCTL 1
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
#define TINY_PROCESS_PDEATH_REAPER 1
#endif
#endif

#if defined(TINY_PROCESS_PDEATH_PRCTL)
#include <sys/prctl.h>
#elif defined(TINY_PROCESS_PDEATH_REAPER)
#include <sys/event.h>
#include <sys/types.h>
#endif

namespace TinyProcessLib {

namespace {

/// Arrange for this process to be killed when `manager_pid` dies.
///
/// Called in the forked child, after the pipes are wired up but before exec, so
/// whatever we set up here survives into the engine.
///
/// Why this exists: a chess engine that is mid-search is not reading its stdin,
/// so it never notices the EOF that arrives when the manager dies. It keeps
/// running, reparented to init, burning a core until someone kills it by hand.
/// An engine blocked reading stdin does exit on EOF -- which is exactly why
/// testing this with a well-behaved engine shows nothing. The exposure is one
/// stray per game in flight, and more if engines ponder.
///
/// In-process cleanup cannot close this hole. SIGKILL and a hard crash run no
/// handler, so the guarantee has to come from the OS.
void requestDeathWithParent(pid_t manager_pid) noexcept {
#if defined(TINY_PROCESS_PDEATH_PRCTL)
  /// Linux: the kernel does it for us.
  prctl(PR_SET_PDEATHSIG, SIGKILL);

  /// prctl fires on the death of the *thread* that forked us, and there is a
  /// window between fork() and the line above in which it can already have
  /// gone. If it did, the signal we just armed will never be delivered, so
  /// check by hand and quit rather than becoming the orphan we set out to
  /// prevent.
  if(getppid() != manager_pid)
    _exit(EXIT_FAILURE);

#elif defined(TINY_PROCESS_PDEATH_REAPER)
  /// macOS and the BSDs have no equivalent: nothing in the kernel will signal a
  /// child when its parent dies, and a process cannot arrange its own death
  /// after it has exec'd. So we leave a small watcher behind.
  ///
  /// Forking here, before exec, is what makes the watcher useful: our pid is
  /// the pid the engine is about to become, so the watcher's getppid() *is* the
  /// engine. That also keeps the engine a direct child of the manager, so
  /// waitpid() and the exit-status paths above are untouched -- a detached
  /// double-fork would have broken both.
  ///
  /// The engine's pid is taken BEFORE the fork. It used to be getppid() in the
  /// watcher, which is 1 (launchd) if the manager died in between -- and the
  /// watcher then went on to kill(1, SIGKILL) as "the engine". Found
  /// while looking for how engines had been orphaned.
  const pid_t engine_pid = getpid();

  pid_t reaper = fork();
  if(reaper != 0) {
    /// We are the engine-to-be. If the manager died before the watcher existed,
    /// no one is watching anyone: quit now instead of becoming the orphan.
    if(reaper > 0 && getppid() != manager_pid)
      _exit(EXIT_FAILURE);
    return; /// carry on to exec (or the fork failed: nothing more we can do)
  }

  /// The watcher is a fork of the manager and has its name. `pkill banksia`,
  /// `killall banksia` or Ctrl-C in a terminal that also holds it would kill it
  /// together with the manager, and the engine -- the thing it exists to kill --
  /// would live on (measured: 4 of 4 engines orphaned by `pkill`).
  /// Only a SIGKILL can stop it now. It ends by itself when the engine or the
  /// manager does.
  signal(SIGTERM, SIG_IGN);
  signal(SIGINT, SIG_IGN);
  signal(SIGHUP, SIG_IGN);
  signal(SIGQUIT, SIG_IGN);
  signal(SIGPIPE, SIG_IGN);

  /// Drop every inherited descriptor. Holding the write end of the engine's
  /// stdout would keep the manager from ever seeing EOF on it, i.e. we would
  /// hide the very engine death the manager is watching for.
  int devnull = ::open("/dev/null", O_RDWR);
  if(devnull >= 0) {
    dup2(devnull, 0);
    dup2(devnull, 1);
    dup2(devnull, 2);
    if(devnull > 2)
      close(devnull);
  }
  {
    int fd_max = std::min(8192, static_cast<int>(sysconf(_SC_OPEN_MAX)));
    if(fd_max < 0)
      fd_max = 8192;
    for(int fd = 3; fd < fd_max; fd++)
      close(fd);
  }

  /// The engine-to-be has already ended (its exec failed, or it quit above because
  /// the manager was gone): its pid must not be signalled any more, a stranger may
  /// have it.
  if(getppid() != engine_pid)
    _exit(0);

  int kq = kqueue();
  if(kq < 0)
    _exit(0); /// no way to watch: better to vanish than to linger

  /// Watch both. The manager dying is the case we are here for; the engine
  /// dying first is the common case, and we have to notice it or we would sit
  /// here for the rest of the tournament, once per engine ever started.
  struct kevent ev;

  EV_SET(&ev, manager_pid, EVFILT_PROC, EV_ADD | EV_ENABLE, NOTE_EXIT, 0, nullptr);
  if(kevent(kq, &ev, 1, nullptr, 0, nullptr) < 0) {
    /// ESRCH: the manager is already gone, which is the answer, not an error.
    kill(engine_pid, SIGKILL);
    _exit(0);
  }

  EV_SET(&ev, engine_pid, EVFILT_PROC, EV_ADD | EV_ENABLE, NOTE_EXIT, 0, nullptr);
  if(kevent(kq, &ev, 1, nullptr, 0, nullptr) < 0)
    _exit(0); /// engine already gone (exec failed, most likely)

  for(;;) {
    struct kevent out;
    int n = kevent(kq, nullptr, 0, &out, 1, nullptr);
    if(n < 0) {
      if(errno == EINTR)
        continue;
      _exit(0);
    }
    if(n == 0)
      continue;
    if(static_cast<pid_t>(out.ident) == manager_pid)
      kill(engine_pid, SIGKILL);
    _exit(0);
  }

#else
  (void)manager_pid;
#endif
}

} // namespace


Process::Data::Data() noexcept : id(-1) {}

Process::Process(const std::function<void()> &function,
                 std::function<void(const char *, size_t)> read_stdout,
                 std::function<void(const char *, size_t)> read_stderr,
                 bool open_stdin, const Config &config) noexcept
    : closed(true), read_stdout(std::move(read_stdout)), read_stderr(std::move(read_stderr)), open_stdin(open_stdin), config(config) {
  open(function);
  async_read();
}

Process::id_type Process::open(const std::function<void()> &function) noexcept {
  if(open_stdin)
    stdin_fd = std::unique_ptr<fd_type>(new fd_type);
  if(read_stdout)
    stdout_fd = std::unique_ptr<fd_type>(new fd_type);
  if(read_stderr)
    stderr_fd = std::unique_ptr<fd_type>(new fd_type);

  int stdin_p[2], stdout_p[2], stderr_p[2];

  if(stdin_fd && pipe(stdin_p) != 0)
    return -1;
  if(stdout_fd && pipe(stdout_p) != 0) {
    if(stdin_fd) {
      close(stdin_p[0]);
      close(stdin_p[1]);
    }
    return -1;
  }
  if(stderr_fd && pipe(stderr_p) != 0) {
    if(stdin_fd) {
      close(stdin_p[0]);
      close(stdin_p[1]);
    }
    if(stdout_fd) {
      close(stdout_p[0]);
      close(stdout_p[1]);
    }
    return -1;
  }

  /// Read it here rather than with getppid() in the child: we need a value we
  /// know was valid before the fork, to spot the parent dying in between.
  const pid_t manager_pid = getpid();

  id_type pid = fork();

  if(pid < 0) {
    if(stdin_fd) {
      close(stdin_p[0]);
      close(stdin_p[1]);
    }
    if(stdout_fd) {
      close(stdout_p[0]);
      close(stdout_p[1]);
    }
    if(stderr_fd) {
      close(stderr_p[0]);
      close(stderr_p[1]);
    }
    return pid;
  }
  else if(pid == 0) {
    if(stdin_fd)
      dup2(stdin_p[0], 0);
    if(stdout_fd)
      dup2(stdout_p[1], 1);
    if(stderr_fd)
      dup2(stderr_p[1], 2);
    if(stdin_fd) {
      close(stdin_p[0]);
      close(stdin_p[1]);
    }
    if(stdout_fd) {
      close(stdout_p[0]);
      close(stdout_p[1]);
    }
    if(stderr_fd) {
      close(stderr_p[0]);
      close(stderr_p[1]);
    }

    if(!config.inherit_file_descriptors) {
      // Optimization on some systems: using 8 * 1024 (Debian's default _SC_OPEN_MAX) as fd_max limit
      int fd_max = std::min(8192, static_cast<int>(sysconf(_SC_OPEN_MAX))); // Truncation is safe
      if(fd_max < 0)
        fd_max = 8192;
      for(int fd = 3; fd < fd_max; fd++)
        close(fd);
    }

    setpgid(0, 0);

    /// Must come after the fd shuffle above (the reaper inherits whatever is
    /// open at this point) and before function(), which execs the engine.
    ///
    /// Note that setpgid(0, 0) just put us in our own process group, so a group
    /// kill aimed at the manager does not reach engines either -- one more path
    /// by which they outlive it, and one more reason this cannot be left to
    /// signal propagation.
    requestDeathWithParent(manager_pid);
    //TODO: See here on how to emulate tty for colors: http://stackoverflow.com/questions/1401002/trick-an-application-into-thinking-its-stdin-is-interactive-not-a-pipe
    //TODO: One solution is: echo "command;exit"|script -q /dev/null

    if(function)
      function();

    _exit(EXIT_FAILURE);
  }

  /// The child's own process group is made here too, not only by the child: kill() signals the group
  /// (-pid), and the child closes thousands of descriptors before it gets to its setpgid(). A kill sent
  /// in that time (an engine started and stopped at once) found no such group and was lost: the
  /// engine ran on, and whoever waited for its end, e.g. PlayerMng's tick thread, waited for ever.
  /// EACCES (the child has called exec already) means that it is done.
  setpgid(pid, pid);

  if(stdin_fd)
    close(stdin_p[0]);
  if(stdout_fd)
    close(stdout_p[1]);
  if(stderr_fd)
    close(stderr_p[1]);

  if(stdin_fd)
    *stdin_fd = stdin_p[1];
  if(stdout_fd)
    *stdout_fd = stdout_p[0];
  if(stderr_fd)
    *stderr_fd = stderr_p[0];

  closed = false;
  data.id = pid;
  return pid;
}

Process::id_type Process::open(const std::vector<string_type> &arguments, const string_type &path, const environment_type *environment) noexcept {
  return open([&arguments, &path, &environment] {
    /// _exit, never exit, in the forked child: exit() runs the parent's
    /// atexit handlers and static destructors here (in Banksia GUI the ggml
    /// Metal teardown aborted: "Banksia GUI quit unexpectedly" once for each
    /// engine whose working folder was missing) and flushes stdio
    /// buffers copied from the parent a second time
    if(arguments.empty())
      _exit(127);

    std::vector<const char *> argv_ptrs;
    argv_ptrs.reserve(arguments.size() + 1);
    for(auto &argument : arguments)
      argv_ptrs.emplace_back(argument.c_str());
    argv_ptrs.emplace_back(nullptr);

    if(!path.empty()) {
      if(chdir(path.c_str()) != 0)
        _exit(1);
    }

    if(!environment)
      execv(arguments[0].c_str(), const_cast<char *const *>(argv_ptrs.data()));
    else {
      std::vector<std::string> env_strs;
      std::vector<const char *> env_ptrs;
      env_strs.reserve(environment->size());
      env_ptrs.reserve(environment->size() + 1);
      for(const auto &e : *environment) {
        env_strs.emplace_back(e.first + '=' + e.second);
        env_ptrs.emplace_back(env_strs.back().c_str());
      }
      env_ptrs.emplace_back(nullptr);

      execve(arguments[0].c_str(), const_cast<char *const *>(argv_ptrs.data()), const_cast<char *const *>(env_ptrs.data()));
    }
  });
}

Process::id_type Process::open(const std::string &command, const std::string &path, const environment_type *environment) noexcept {
  return open([&command, &path, &environment] {
    if(!path.empty()) {
      if(chdir(path.c_str()) != 0)
        _exit(1);
    }

    if(!environment)
      execl("/bin/sh", "/bin/sh", "-c", command.c_str(), nullptr);
    else {
      std::vector<std::string> env_strs;
      std::vector<const char *> env_ptrs;
      env_strs.reserve(environment->size());
      env_ptrs.reserve(environment->size() + 1);
      for(const auto &e : *environment) {
        env_strs.emplace_back(e.first + '=' + e.second);
        env_ptrs.emplace_back(env_strs.back().c_str());
      }
      env_ptrs.emplace_back(nullptr);
      execle("/bin/sh", "/bin/sh", "-c", command.c_str(), nullptr, env_ptrs.data());
    }
  });
}

void Process::async_read() noexcept {
  if(data.id <= 0 || (!stdout_fd && !stderr_fd))
    return;

  stdout_stderr_thread = std::thread([this] {
    std::vector<pollfd> pollfds;
    std::bitset<2> fd_is_stdout;
    if(stdout_fd) {
      fd_is_stdout.set(pollfds.size());
      pollfds.emplace_back();
      pollfds.back().fd = fcntl(*stdout_fd, F_SETFL, fcntl(*stdout_fd, F_GETFL) | O_NONBLOCK) == 0 ? *stdout_fd : -1;
      pollfds.back().events = POLLIN;
    }
    if(stderr_fd) {
      pollfds.emplace_back();
      pollfds.back().fd = fcntl(*stderr_fd, F_SETFL, fcntl(*stderr_fd, F_GETFL) | O_NONBLOCK) == 0 ? *stderr_fd : -1;
      pollfds.back().events = POLLIN;
    }
    auto buffer = std::unique_ptr<char[]>(new char[config.buffer_size]);
    bool any_open = !pollfds.empty();
    while(any_open && (poll(pollfds.data(), pollfds.size(), -1) > 0 || errno == EINTR)) {
      any_open = false;
      for(size_t i = 0; i < pollfds.size(); ++i) {
        if(pollfds[i].fd >= 0) {
          if(pollfds[i].revents & POLLIN) {
            const ssize_t n = read(pollfds[i].fd, buffer.get(), config.buffer_size);
            if(n > 0) {
              if(fd_is_stdout[i])
                read_stdout(buffer.get(), static_cast<size_t>(n));
              else
                read_stderr(buffer.get(), static_cast<size_t>(n));
            }
            // n == 0 means EOF (the write end of the pipe was closed). On some
            // platforms (notably macOS) the kernel reports POLLIN at EOF without
            // also raising POLLHUP in the same revents cycle. The original code
            // only disabled the fd on n < 0, so at EOF it kept returning from
            // poll() immediately and read()ing 0 bytes in a tight loop, burning
            // 100% of a CPU core until POLLHUP eventually arrived. Treat EOF the
            // same as an error and close this fd.
            else if(n == 0 || (n < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) {
              pollfds[i].fd = -1;
              continue;
            }
          }
          if(pollfds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            pollfds[i].fd = -1;
            continue;
          }
          any_open = true;
        }
      }
    }
  });
}

int Process::get_exit_status() noexcept {
  if(data.id <= 0)
    return -1;

  int exit_status;
  id_type p;
  do {
    p = waitpid(data.id, &exit_status, 0);
  } while(p < 0 && errno == EINTR);

  if(p < 0 && errno == ECHILD) {
    // PID doesn't exist anymore, return previously sampled exit status (or -1)
    return data.exit_status;
  }
  else {
    // store exit status for future calls
    if(WIFSIGNALED(exit_status))
      data.term_signal = WTERMSIG(exit_status);
    if(exit_status >= 256)
      exit_status = exit_status >> 8;
    data.exit_status = exit_status;
  }

  {
    std::lock_guard<std::mutex> lock(close_mutex);
    closed = true;
  }
  close_fds();

  return exit_status;
}

int Process::get_term_signal() const noexcept {
  return data.term_signal;
}

bool Process::try_get_exit_status(int &exit_status) noexcept {
  if(data.id <= 0)
    return false;

  const id_type p = waitpid(data.id, &exit_status, WNOHANG);
  if(p < 0 && errno == ECHILD) {
    // PID doesn't exist anymore, set previously sampled exit status (or -1)
    exit_status = data.exit_status;
    return true;
  }
  else if(p <= 0) {
    // Process still running (p==0) or error
    return false;
  }
  else {
    // store exit status for future calls
    if(WIFSIGNALED(exit_status))
      data.term_signal = WTERMSIG(exit_status);
    if(exit_status >= 256)
      exit_status = exit_status >> 8;
    data.exit_status = exit_status;
  }

  {
    std::lock_guard<std::mutex> lock(close_mutex);
    closed = true;
  }
  close_fds();

  return true;
}

void Process::close_fds() noexcept {
  if(stdout_stderr_thread.joinable()) {
    // Local change: close_fds() is reached from get_exit_status(), and a
    // caller can arrive there from inside the read callback -- which runs ON
    // this thread. Joining ourselves returns EDEADLK, std::thread::join turns
    // that into an exception, and this function is noexcept, so the process
    // aborted. `banksia -u -d DIR` did exactly that after detecting the
    // engines, and wrote no engines.json.
    if(stdout_stderr_thread.get_id() == std::this_thread::get_id())
      stdout_stderr_thread.detach();
    else
      stdout_stderr_thread.join();
  }

  if(stdin_fd)
    close_stdin();
  if(stdout_fd) {
    if(data.id > 0)
      close(*stdout_fd);
    stdout_fd.reset();
  }
  if(stderr_fd) {
    if(data.id > 0)
      close(*stderr_fd);
    stderr_fd.reset();
  }
}

bool Process::write(const char *bytes, size_t n) {
  if(!open_stdin)
    throw std::invalid_argument("Can't write to an unopened stdin pipe. Please set open_stdin=true when constructing the process.");

  std::lock_guard<std::mutex> lock(stdin_mutex);
  if(stdin_fd) {
    if(::write(*stdin_fd, bytes, n) >= 0) {
      return true;
    }
    else {
      return false;
    }
  }
  return false;
}

void Process::close_stdin() noexcept {
  std::lock_guard<std::mutex> lock(stdin_mutex);
  if(stdin_fd) {
    if(data.id > 0)
      close(*stdin_fd);
    stdin_fd.reset();
  }
}

void Process::kill(bool force) noexcept {
  std::lock_guard<std::mutex> lock(close_mutex);
  if(data.id > 0 && !closed) {
    if(force)
      ::kill(-data.id, SIGKILL); // uncatchable: a misbehaving engine cannot ignore it
    else
      ::kill(-data.id, SIGTERM); // polite request; an engine may catch/ignore this
  }
}

void Process::kill(id_type id, bool force) noexcept {
  if(id <= 0)
    return;

  if(force)
    ::kill(-id, SIGKILL); // uncatchable
  else
    ::kill(-id, SIGTERM);
}

} // namespace TinyProcessLib
