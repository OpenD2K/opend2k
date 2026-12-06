"""Keeps a model in memory between jobs for uk_ai_studio.py (used by firered_take.py and seedvc_take.py --serve).

serve(path, load, run): listens on the Unix socket `path` at once (a client that connects while the model loads waits
in the backlog), calls load() once, then run(model, jobs) per request. A request is one line of JSON, a job list; the
reply is one line, {"ok": true} or {"error": "..."}. The process exits when its stdin closes (the studio is gone).
call(env, jobs) is the client: False when the environment variable `env` names no live socket."""
import json, os, socket, sys, threading, traceback


def serve(path, load, run):
    threading.Thread(target=lambda: (sys.stdin.read(), os._exit(0)), daemon=True).start()
    if os.path.exists(path):
        os.unlink(path)
    s = socket.socket(socket.AF_UNIX)
    s.bind(path)
    s.listen(4)
    model = load()
    print(f'ready: {path}', flush=True)
    while True:
        c, _ = s.accept()
        with c, c.makefile('rb') as r:
            try:
                run(model, json.loads(r.readline()))
                reply = dict(ok=True)
            except Exception:
                reply = dict(error=traceback.format_exc()[-2000:])
            c.sendall(json.dumps(reply).encode() + b'\n')


def call(env, jobs):
    path = os.environ.get(env)
    if not path or not os.path.exists(path):
        return False
    with socket.socket(socket.AF_UNIX) as s:
        s.connect(path)
        s.sendall(json.dumps(jobs, ensure_ascii=False).encode() + b'\n')
        reply = json.loads(s.makefile('rb').readline() or b'{"error": "worker closed the connection"}')
    if 'error' in reply:
        raise RuntimeError(reply['error'])
    return True
