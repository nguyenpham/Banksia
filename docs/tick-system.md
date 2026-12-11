# The tick system

Banksia does its background work on a clock. A timer
thread fires 50 times a second; everything that has to happen without being
asked — starting games, noticing that an engine has died, flagging a clock,
reaping finished games, saving the resume file — happens on that tick.

This document describes how it works, what was measured, and the design
decisions that came out of the measurements.

---

## 1. How it works

### The timer

`3rdparty/cpptime` provides `CppTime::Timer`, a small periodic scheduler with
one worker thread. Two classes own one:

| owner | created in | period |
|---|---|---|
| `GameMng` (so also `TourMng`, which derives from it) | `startTicking()` | 20 ms |
| `JsonMaker` | `kickStart()` | 20 ms |

Both call the same thing on each firing:

```cpp
mainTimerId = timer.add(std::chrono::milliseconds(20),
                        [=, this](CppTime::timer_id) { tick(); },
                        std::chrono::milliseconds(20));
```

### `Tickable`

`base/tickable.h` is the whole contract:

```cpp
virtual void tick()
{
    tickCount++;
    if (tickMutex.try_lock()) {
        tickWork();
        tickMutex.unlock();
    }
}
```

Two properties matter and are easy to miss:

- **A tick never queues.** If the previous one is still running, this one is
  dropped. Housekeeping that is late is fine; a backlog on a timer thread is
  not.
- **`tickCount` counts attempts, not completions.** It advances even when the
  work was skipped. Anything derived from `tickCount` therefore keeps real
  time, while anything counted *inside* `tickWork()` does not.

### The chain

One firing walks the whole application:

```
CppTime worker thread  (every 20 ms)
└── TourMng::tick()                       [Tickable::try_lock]
    └── TourMng::tickWork()
        ├── GameMng::tickWork()
        │   ├── playerMng.tick()          ── every tick, 20 ms
        │   │   └── for each Player: Player::tick()
        │   │       └── Engine::tickWork()   handshake, ping, idle, kill
        │   └── if (tickCount & 3) return;   ── gated
        │       └── for each Game: Game::tick()
        │           └── Game::tickWork()     state machine, clocks, crashes
        ├── playMatches()                 ── every tick, 20 ms
        └── resume-file and engine-log countdowns
```

So there are three cadences, not one:

| work | cadence |
|---|---|
| engine handshake, ping, idle and kill timers | 20 ms |
| starting new matches (`playMatches`) | 20 ms |
| game state machine, clock checks, crash checks, reaping | **80 ms** |

### Timeouts are durations, not tick counts

Every engine timeout — handshake, ping, idle, kill — is a `Stopwatch` (how long
since the last `reset()`) or a `Deadline` (a one-shot countdown, with
`armAtLeast()` for "extend but never shorten"), both in `base/tickable.h`. None
is a count of ticks. Counting ticks would encode the timer period in a dozen
constants, so changing `milliseconds(20)` or a gate would silently move every
timeout with it; and a counter incremented inside `tickWork()`, which a
contended tick skips, would give an engine *longer* than its stated timeout
under load. Measuring the clock removes both effects: a dropped tick delays only
the *check*, not the deadline being checked.

| timer | type |
|---|---|
| engine start, kill, detach | `initDeadline`, `killDeadline`, `deattachDeadline` |
| ping, idle | `pingWatch`, `idleWatch` |
| time in the current state | `stateWatch`, read through `Player::inStateFor(ms)` |
| WinBoard's delay before ready | `readyDelay` (144 s) |
| `-u` engine probing | `testDeadline`, `finishing`, `probeDeadline`, `idleWatch` |
| a finished game before it is freed | `deleteGrace` (13 s) |

One tick counter survives on purpose. The debug replay of a recorded engine
conversation paces one line every other tick — it is pacing against the loop,
not against the clock — so it keeps its own `debugReplayTick`.

---

## 2. What was measured

A tournament of very short games isolates the tick system, because almost none
of the wall clock is thinking time. Twelve games at `st=0.01` (10 ms per move),
one at a time, on an otherwise idle machine:

```
wall clock 51.9 s   engine time from the Tech table 0.7 s/game
```

Eight and a half seconds of chess inside fifty-two seconds of tournament. The
missing forty-three were tick latency (with the game loop gated to 640 ms): the game state machine advances one step
per gated tick, and a game passes through several of them —
`begin → ready → playing`, then `stopped → ending → ended → removed`.

Sweeping the gate, same workload, back to back:

| gate | interval | wall clock |
|---|---|---|
| `& 31` | 640 ms | 52.6 s |
| `& 15` | 320 ms | 40.5 s |
| `& 7` | 160 ms | 35.5 s |
| **`& 3`** | **80 ms** | **29.4 s** |
| `& 1` | 40 ms | 29.2 s |
| `& 0` | 20 ms | 29.2 s |

The knee is at 80 ms, which is the gate Banksia uses. Below it there is nothing left to win: what remains is
process startup and real thinking. At 24 games with concurrency 4 the same
change is **25.7 s → 17.4 s**.

The cost is small and bounded. The work behind the gate is
proportional to the number of games in flight, which the concurrency setting
caps — typically 1 to 16 — so looking eight times as often multiplies a very
short loop. Player ticking, which is the part that scales with engine count,
was already running on every tick and is untouched.

---

## 3. Details worth knowing

### The "no timer" sentinel

A class that has no timer running holds a named constant rather than a magic
number:

```cpp
static constexpr CppTime::timer_id noTimerId =
        (std::numeric_limits<CppTime::timer_id>::max)();
```

CppTime allocates ids from 0 upwards, so the largest representable id can never
collide with a real one.

### The timer thread lives only while ticking

`CppTime::Timer` starts a worker thread in its constructor. `GameMng` and
`JsonMaker` therefore hold it through a `std::unique_ptr<CppTime::Timer>`,
created in `startTicking()` and released in `stopTicking()`, so the program owns
no timer thread while nothing is ticking.

### A timer may be destroyed from its own callback

`JsonMaker::completed()` and `GameMng::stopTicking()` run on the timer's worker
thread (they are reached from `tick()`) and release the timer, so `~Timer` runs
on the thread it owns. Joining itself would abort, and detaching is not enough
either, because `run()` still has work to do once the callback returns: locking
the `Timer`'s mutex, then reading its event table.

So in `3rdparty/cpptime/cpptime.h` the mutex, condition variable, `done`
flag and event tables live in a `Timer::State` held by `shared_ptr`. The
worker thread gets its own copy and `run()` is static, so it never touches the
`Timer` object; after each callback it re-locks and returns if `done` is set.
The destructor does not clear the events (one of them is the callback that is
running); the State is freed by whichever of the Timer and the thread lets go
of it last.

Checked with a standalone program that destroys the Timer from its callback 200
times and then scribbles over the freed block (macOS, Apple clang, `-std=c++20`):
the original header — AddressSanitizer `heap-use-after-free`; this one — clean
under AddressSanitizer and ThreadSanitizer.

## 4. Fixed since version 3

### The vendored bounds check in cpptime

```cpp
if(events.size() == 0 || events.size() <= id) { return false; }   // was <
events[id].valid = false;
```

An id exactly equal to `events.size()` is one past the end and passed the guard.
`add()` never returns such an id, so this needed a wrong id to reach, but it is a one-past-the-end write and the
fix is one character. It is in `3rdparty/cpptime/cpptime.h`, so it is called out
here rather than left to be discovered in a diff.

---

## 5. Ideas measured and rejected

Two suggested improvements were measured and turned out to describe a cost that
does not exist. They are recorded here rather than quietly dropped, because "we
measured it and it was already fine" is the more useful result.

### `playMatches()` scanning at 50 Hz

The claim was that `playMatches()` walks the whole match list under a lock fifty
times a second whenever a slot is free, and that this would hurt on a large
tournament. Instrumented with a call counter, a scan counter and a nanosecond
timer, on a 24-engine round robin (276 match records, concurrency 1):

```
PROBE playMatches: calls=3260  scans=2  total_ms=2  records=276
```

**Two scans in sixty-five seconds, two milliseconds in total.** The early return

```cpp
if (static_cast<int>(gameList.size()) >= gameConcurrency) return;
```

catches essentially every call; the list is only walked when a slot has actually
opened, which is once per game start. The thread-budget path — the case that
looked pathological, where a slot is free but no match may
start — was tested too (`base.concurrencyThreads=true`, budgets of 1 and 3) and
scanned 2 and 4 times respectively.

There is nothing here to optimise. Left exactly as it was.

### Event-driven wakeups instead of polling

The idea was that "an engine replied" and "a game finished" are events, and
waiting up to a tick to act on them is waste. The sweep in section 2 settles it:

```
mask 3 (80ms)  29.4 s      mask 1 (40ms)  29.2 s      mask 0 (20ms)  29.2 s
```

Between an 80 ms gate and ticking on every 20 ms firing there is 0.2 s across
twelve games — about 17 ms per game. A condition variable signalled by the
engine reader thread could recover that 17 ms in exchange for a second
synchronisation path between the reader threads and the tick. That is not a
trade worth making. Not built.

## 6. The regression test

`tests/run-tests.sh` has *12 trivial games finish promptly*: twelve games at
`st=0.01`, concurrency 1, against a wall-clock budget. It was verified to work
in both directions — with the gate at 640 ms it fails at 56 s, and at 80 ms it
passes at 28–34 s.

The budget is 45 s, which sits between 28–34 s (80 ms gate) and 53–56 s (640 ms) with
roughly 30% headroom. That is a real margin but not a generous one, so
`BANKSIA_TICK_BUDGET` overrides it; the test is checking that housekeeping has
not slowed down, not that any particular machine is fast.

`tests/stub-engine.py` — a UCI engine that plays a few moves and then exits
mid-search — is kept alongside it for measuring how quickly a dead engine is
noticed.
