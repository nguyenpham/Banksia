# Orphan engines: making the OS kill what we cannot

When a tournament manager dies, its engines must die too. Getting this right
needs help from the kernel on every platform, and each platform gives different
help. This is what Banksia does and why.

## The problem

Kill a manager mid-game and the engines it started do not necessarily go with
it. Unix reparents them to `init`/`launchd` and lets them run. Each one is a
chess engine, so each one pins a core at 100% until somebody notices.

The exposure is **one stray per game in flight**, not one per tournament, and
more again if engines ponder. At `-concurrency 8` a single crash can leave eight
engines competing for the machine.

### Why it is easy to miss

An engine blocked reading stdin *does* exit by itself: the pipe closes when the
manager dies, the read returns EOF, and a well-written engine treats EOF as
`quit`. Stockfish reads stdin on a separate thread and does exactly this.

An engine that is **mid-search** is not reading stdin at all. It never sees the
EOF. It finishes its search, writes a bestmove into a pipe with no reader, and
waits for a command that will never come.

So the behaviour depends on which engine you tested with, and testing with a
good one shows nothing at all. That is why `tests/stubborn-engine.py` is
deliberately the unhelpful kind -- it ignores stdin while it thinks. What we
need to measure is the manager's guarantee, not the engine's politeness.

### Why in-process cleanup is not enough

The obvious fix -- kill the engines in a destructor, an `atexit` handler, or a
`SIGTERM` handler -- covers only the tidy cases. It does nothing for `SIGKILL`,
a segfault, the OOM killer, or a power cut, and those are exactly the cases
where a long unattended run dies. The test therefore uses `SIGKILL`: passing it
requires a guarantee that lives outside our process.

One more path worth knowing about: the child calls `setpgid(0, 0)`, putting
each engine in its own process group. That is deliberate -- it stops a Ctrl-C
in the terminal from racing us to the engines -- but it also means a
process-group kill aimed at the manager will not reach them.

## What each platform provides

| Platform | Mechanism | Guarantee |
|---|---|---|
| Windows | Job object, `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` | Kernel. Engines die when the last handle to the job closes, however the manager died |
| Linux | `prctl(PR_SET_PDEATHSIG, SIGKILL)` | Kernel. Signal delivered on parent death |
| macOS, BSD | Reaper process per engine, `kqueue` + `EVFILT_PROC`/`NOTE_EXIT` | Ours. A watcher outlives the manager and kills the engine |

Windows is handled in `process_win.cpp`; the two Unix paths are in
`process_unix.cpp`, in `requestDeathWithParent()`.

### Linux

Three lines, and the kernel does the work:

```c
prctl(PR_SET_PDEATHSIG, SIGKILL);
if (getppid() != manager_pid)   // parent died before we got here
    _exit(EXIT_FAILURE);
```

The check is not paranoia. `PR_SET_PDEATHSIG` fires on the death of the
*thread* that forked us, and there is a window between `fork()` and the `prctl`
call in which that thread can already have gone -- in which case the signal we
just armed will never arrive. Comparing against a pid captured **before** the
fork closes it.

### macOS and BSD

There is no equivalent. Nothing in the kernel signals a child when its parent
dies, and a process cannot arrange its own death after it has `exec`'d -- the
code that would do the arranging is gone, replaced by the engine.

So we leave a watcher behind. In the forked child, after the pipes are wired up
but **before** exec:

```
manager                     (pid P)
  └── child                 (pid E)  -- will become the engine
        └── reaper          forked here, so its getppid() is E
```

Forking at that moment is what makes this work: our pid is the pid the engine is
about to become, so the reaper's `getppid()` *is* the engine. The engine also
stays a direct child of the manager, so `waitpid()` and the exit-status paths
are untouched -- a detached double-fork would have broken both.

The reaper then watches two pids and exits on the first to die:

- **manager exits** -> `kill(engine, SIGKILL)`, then exit. This is the case we
  are here for.
- **engine exits** -> just exit. This is the common case, and we must handle it
  or a reaper would accumulate for every engine ever started.

`EV_ADD` returning `ESRCH` for the manager is not an error -- it means the
manager is already gone, which is the answer. Kill the engine and exit.

Two details that are easy to get wrong:

- The reaper must **drop every inherited descriptor**. Holding the write end of
  the engine's stdout would stop the manager from ever seeing EOF on it, hiding
  the very engine death the manager is watching for. It redirects 0/1/2 to
  `/dev/null` and closes the rest.
- No zombies accumulate. If the engine exits first the reaper's parent is
  already gone, so the reaper is reparented to `launchd` and reaped there; if
  the manager exits first the reaper kills the engine and follows it down the
  same path.

### Cost

Measured on macOS, one reaper per live engine:

| | RSS |
|---|---|
| `banksia` manager | 8.2 MB |
| reaper (fork of it) | 1.0 MB |

Copy-on-write does the work: forking a much larger manager binary (56 MB)
costs about the same, 1.1 MB a reaper. At `-concurrency 2` (4 engines) that is
4 MB. The count stays flat across a long run -- reapers are recycled with their
engines, not accumulated.

## Testing

```sh
tests/orphan-test.sh [path-to-manager]      # start engines, SIGKILL/SIGTERM the manager
tests/check-linux-path.sh                   # compile the Linux branch from a Mac
```

`check-linux-path.sh` exists because the platform we are not on is dead code
that compiles for nobody, which is how it rots. It shims `<sys/prctl.h>` and
forces the Linux branch through the compiler. It proves the code compiles, not
that it works -- `prctl` semantics still need a real Linux run.

### Results

Without the reaper, macOS, three runs: **3/3 orphaned an engine.** The
survivor was reparented to `launchd` (ppid 1) and still running when the test
killed it.

With it:

| | SIGTERM | SIGKILL | NAME |
|---|---|---|---|
| `banksia` | ok | ok | ok |
| `banksia-xq` | ok | ok | ok |

Six consecutive runs of the pair on `banksia`, no orphans. A 12-game
three-engine tournament with real engines finishes with correct results, exit
status 0, and nothing left behind.

## Three details of the watcher (macOS)

Three ways an engine could get past the reaper, and how `requestDeathWithParent()`
(`src/3rdparty/process/process_unix.cpp`) closes them:

| # | Hole | Closed by |
|---|---|---|
| 1 | The watchers are forks of the manager and have **its name**. `pkill banksia`, `killall banksia`, a terminal's SIGHUP or Ctrl-C would reach them together with the manager, so they would die before they could kill their engines (measured with a naive watcher, 2 games at a time, manager stopped with `pkill -f <name>`: **4 of 4 engines orphaned**) | the watcher ignores SIGTERM, SIGINT, SIGHUP, SIGQUIT and SIGPIPE; it ends when the engine or the manager does. `pkill` leaves 0 engines behind |
| 2 | Taking the engine's pid with `getppid()` *after* the watcher's own fork: if the manager died in between, that is 1 (`launchd`), and the watcher would `kill(1, SIGKILL)` as "the engine" | the engine pid is `getpid()` taken before the fork; the watcher quits if its parent is not that pid |
| 3 | Until the watcher exists (after an 8,192-descriptor close loop, `setpgid`) an engine has no one watching it | the engine-to-be checks `getppid() == manager_pid` right after forking the watcher and exits if the manager is gone (0 of 30 SIGKILLs at 0–0.58 s after start left an engine behind) |

`tests/orphan-test.sh` has a third case, `NAME`: the manager runs from a copy with a name of its own and is
stopped with `pkill -f`. Without the signal handling of 1 it fails (**1 ORPHANED** of 2 engines); with it,
SIGTERM, SIGKILL and NAME all pass, 0 left behind.

**What is not covered:** `pkill -9 banksia` (SIGKILL by name) kills the watchers too — no catchable
signal can be ignored. Stop a tournament with Ctrl-C or `kill <pid>` (SIGTERM, which the manager handles and the
watchers ignore), or with `kill -9 <manager pid>` alone; after a `pkill -9 banksia`, look for engines
with `ps -Ao pid,ppid,etime,command | awk '$2==1'` and kill them by hand. A watcher with a name of its own (a
re-exec under another file name) would close this too; not done.

## How other managers behave

Same machine, same stub engine, SIGKILL, with Banksia's reaper switched off:

| Manager | Result |
|---|---|
| banksia | 1 of 2 orphaned |
| cutechess-cli | 1 of 2 orphaned |
| fastchess | 1 of 2 orphaned |
| c-chess-cli | 1 of 2 orphaned |

All four leaked equally. This was a shared Unix gap rather than a defect
peculiar to Banksia -- worth recording, because it means anyone who has run long
unattended tournaments on macOS has probably been leaving strays behind without
knowing it.

## `_exit`, not `exit`, in the forked child

`Process::open` (`process_unix.cpp`) forks, wires the pipes and then runs the function that
`chdir`s to the engine's working folder and `exec`s it. When the `chdir` failed, version 3 called
`exit(1)` (and `exit(127)` for an empty command). In a forked child `exit()` runs the
**parent's** `atexit` handlers and static destructors and flushes stdio buffers copied from
the parent a second time: an engine whose working folder no longer existed could make a manager
that registers such handlers abort once per game the engine was paired in. All three calls are now
`_exit`, as the rest of the child code already was.

Checked with a 20-line harness (an `atexit` handler that prints whose pid it runs in, and an
engine `/bin/echo` launched with working folder `/nonexistent-folder`): with `exit`, `atexit ran in
CHILD`; with `_exit`, only the parent's, and the child's exit status 1 still reaches the parent.
