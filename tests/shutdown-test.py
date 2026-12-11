"""Shutdown test for banksia / banksia-xq: engines killed by a system shutdown must not be scored.

Background: a Windows Update restart killed the engines of a running banksia-xq match before
banksia-xq itself; it scored the 12 running games 1-0 "crash", and "-recover" did not replay them. Since then the
core asks banksia::isSystemShuttingDown() (flag set by the console's Ctrl / signal handlers, the GUI's session
manager, and on Windows SM_SHUTTINGDOWN) before it ends a game for a stopped engine or a time loss.

A real shutdown cannot be made on demand, so the console's test hook BANKSIA_SHUTDOWN_TEST_FILE raises the flag
when a file appears, then the test kills the engines (as a shutdown does).

  control : no flag; kill the engines mid-game -> the running games ARE scored "crash" (the crash check still works)
  shutdown: flag, then kill the engines -> no game is scored; banksia is then stopped; "-recover" plays every game
            again, and the final PGN has all of them and no crash.

Usage: python -I tests/shutdown-test.py <banksia-xq.exe> <pikafish.exe> <work dir>
The engine is copied into the work dir under a unique name so only the test's engines are killed.
"""
import os, re, shutil, subprocess, sys, time

BK, ENGINE, WORK = sys.argv[1], sys.argv[2], sys.argv[3]
ENGINE_DIR = os.path.dirname(ENGINE)
NAME = 'shutdowntest-engine.exe'
GAMES = 4


def kill_engines():
    subprocess.run(['taskkill', '/F', '/IM', NAME], capture_output=True)


def pgn_games(path):
    if not os.path.exists(path):
        return []
    txt = open(path, encoding='utf-8', errors='replace').read()
    return re.findall(r'\[Termination "([^"]*)"\]', txt)


def start(folder, extra_env=None, recover=False):
    eng = os.path.join(folder, NAME)
    args = [BK, '-variant', 'xiangqi',
            '-engine', 'name=A', f'cmd={eng}', f'dir={ENGINE_DIR}', 'nodes=150000', 'option.Hash=16', 'option.Threads=1',
            '-engine', 'name=B', f'cmd={eng}', f'dir={ENGINE_DIR}', 'nodes=150000', 'option.Hash=16', 'option.Threads=1',
            '-games', '2', '-rounds', str(GAMES // 2), '-repeat', '-c', '2',
            '-book', 'file=C:/bsg/xq/books/antidraw-pikafish/xq-antidraw.epd',
            '-pgnout', os.path.join(folder, 'games.pgn'), '-yes']
    if recover:
        args.append('-recover')
    env = dict(os.environ)
    env.update(extra_env or {})
    log = open(os.path.join(folder, 'recover.log' if recover else 'run.log'), 'w')
    return subprocess.Popen(args, cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT)


def engines_running():
    out = subprocess.run(['tasklist', '/FI', f'IMAGENAME eq {NAME}'], capture_output=True, text=True).stdout
    return out.count(NAME)


def prepare(name):
    folder = os.path.join(WORK, name)
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    shutil.copy(ENGINE, os.path.join(folder, NAME))
    return folder


def wait_engines(n=4, timeout=30):
    t = time.time()
    while engines_running() < n and time.time() - t < timeout:
        time.sleep(0.2)
    time.sleep(2)  # into the games


ok = True

# control: an engine killed with no shutdown is a crash
folder = prepare('control')
p = start(folder)
wait_engines()
kill_engines()
time.sleep(3)
p.kill(); p.wait(); kill_engines()
terms = pgn_games(os.path.join(folder, 'games.pgn'))
print(f'control : games written {len(terms)}, terminations {terms}')
if 'crash' not in terms:
    print('  FAIL: killing the engines with no shutdown should score a crash'); ok = False

# shutdown: flag first, then the engines die
folder = prepare('shutdown')
flag = os.path.join(folder, 'SHUTDOWN')
p = start(folder, {'BANKSIA_SHUTDOWN_TEST_FILE': flag})
wait_engines()
open(flag, 'w').close()
time.sleep(0.5)
kill_engines()
time.sleep(5)  # banksia keeps ticking; nothing may be scored
terms = pgn_games(os.path.join(folder, 'games.pgn'))
print(f'shutdown: games written after the kill {len(terms)}, terminations {terms}')
if terms:
    print('  FAIL: no game may be written after a shutdown kill'); ok = False
p.kill(); p.wait(); kill_engines()
os.remove(flag)
p = start(folder, recover=True)
try:
    p.wait(timeout=600)
except subprocess.TimeoutExpired:
    p.kill(); print('  FAIL: -recover run did not end'); ok = False
log = open(os.path.join(folder, 'recover.log'), encoding='utf-8', errors='replace').read()
m = re.search(r'Resuming the saved tournament.*?(\d+) of (\d+) games already played', log)
print('recover : ' + (m.group(0) if m else 'no resume line'))
terms = pgn_games(os.path.join(folder, 'games.pgn'))
print(f'recover : games written {len(terms)}, terminations {terms}')
if not m or m.group(1) != '0' or len(terms) != GAMES or 'crash' in terms:
    print(f'  FAIL: expected "0 of {GAMES}" resumed and {GAMES} games without a crash'); ok = False

print('PASS' if ok else 'FAILED')
sys.exit(0 if ok else 1)
