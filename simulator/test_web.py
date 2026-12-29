"""The test of the web requests of the watchers (tfn/web.h) in the simulator, with PING and a fake MCP client:

  python simulator/test_web.py                          # build the simulator, then the test
  python simulator/test_web.py --no-build               # use the library of the last build
  python simulator/test_web.py --frame f318 --shots D   # another board; the screens as PNG files into the folder D

The test, on the fixed clock: the older and the new clients get the list of the tools; notify wakes the screen; ask opens
PING over another app and a tap answers it; a list of options with the wheel; a question that nobody answers; a client
that goes away; two questions at the same time; the cards with the messages and the key.
Exit code 0 = all good.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import sys

import tfnsim as T

META = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
        "io.modelcontextprotocol/clientInfo": {"name": "opencode", "version": "2"},
        "io.modelcontextprotocol/clientCapabilities": {}}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--no-build", action="store_true", help="do not build (use the library of the last build)")
    p.add_argument("--frame", default="f318", help="the board (default f318)")
    p.add_argument("--shots", help="a folder for the screens")
    a = p.parse_args()
    import build
    try:
        dll = build.lib_path("all", a.frame) if a.no_build else build.build("all", frame=a.frame)
    except build.BuildError as e:
        print(f"Build failed: {e}", file=sys.stderr)
        return 1
    data = T.OUT / ("web-data-" + a.frame)
    shutil.rmtree(data, ignore_errors=True)
    data.mkdir(parents=True)
    (data / "nvs.txt").write_text("arcade\tstart_anim\t04\t0\narcade\ttheme\t04\t%d\n" % (2 if a.frame == "f318" else 1), encoding="utf-8")
    board = T.Board(dll, data, headless=True, fixed=1)
    size = board.lcd[0]
    fails = []
    ids = iter(range(1, 1000))

    def check(ok, what):
        print(("OK    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    def shot(name):
        if a.shots:
            Path(a.shots).mkdir(parents=True, exist_ok=True)
            board.screenshot(Path(a.shots) / f"{a.frame}_{name}.png")

    def post(method, params=None, new=False, rid=None):
        params = dict(params or {})
        if new:
            params["_meta"] = META
        body = json.dumps({"jsonrpc": "2.0", "id": rid or next(ids), "method": method, "params": params}, ensure_ascii=False)
        if new:
            return board.web("PING", body, "", META["io.modelcontextprotocol/protocolVersion"], method,
                             params.get("name", ""))
        return board.web("PING", body, "claude-code/2.1 (cli)", "2025-11-25")

    def call(tool, new=False, id=None, **args):
        return post("tools/call", {"name": tool, "arguments": args}, new, id)

    def answer(i, ms=1000):
        """(status, the JSON of the answer) when it is whole in ms, else (0, the text so far)"""
        for _ in range(ms // 50):
            board.run(50)
            done, text = board.web_read(i)
            if done:
                head, _, body = text.partition("\n")
                if "event-stream" in head:
                    body = "".join(ln[6:] for ln in body.split("\n") if ln.startswith("data: "))
                return int(head.split()[0]), json.loads(body) if body else None
        return 0, board.web_read(i)[1]

    def said(r):
        return r[1]["result"]["content"][0]["text"] if r[0] == 200 and r[1] else str(r)

    def finger(x, y):
        """a finger at x, y of the view (in 1/466 of the panel); the board is held as the app wants it"""
        pose = board.orient()
        board.pose(pose)
        board.touch([T.view_to_panel(pose, x * size // 466, y * size // 466, board.lcd)])

    def tap(x, y):
        finger(x, y)
        board.run(60)
        board.touch([])
        board.run(60)

    board.run(5000)
    check("PING: it answers web requests" in board.log(), "the service of PING starts")
    r = answer(post("tools/list"))
    check([t["name"] for t in r[1]["result"]["tools"]] == ["notify", "ask"], "an older client gets the tools")
    r = answer(post("server/discover", new=True))
    check(r[1]["result"]["supportedVersions"] == ["2026-07-28"], "a new client finds the server")
    r = answer(call("notify", new=True, title="thinG OS", text="Build finita: è tutto verde ✅", urgent=False))
    check("on the board" in said(r) and "alert of PING: OpenCode: thinG OS / Build finita: e tutto verde" in board.log(),
          "notify: " + said(r))
    # a question over another app, two options: a tap on the right one
    board.open("DICE")
    board.run(1500)
    q = call("ask", question="The tests are green. Do I merge the branch into main and publish it?", title="thinG OS")
    board.run(1500)
    check(board.app() == "PING", "a question opens PING (now: %s)" % board.app())
    shot("ask2")
    check(not board.web_read(q)[0], "the question waits")
    tap(314, 316)
    r = answer(q)
    check(said(r) == "The user chose: NO", "a tap answers: " + said(r))
    shot("sent")
    board.run(2500)
    check(board.app() != "PING", "PING closes after the answer (now: %s)" % board.app())
    # a list: the second one with taps
    q = call("ask", new=True, question="Quale versione pubblico?", options=["Solo il knob", "Knob e orologio", "Nessuna",
                                                                         "Chiedimelo domani"], urgent=True)
    board.run(1500)
    shot("ask4")
    tap(233, 354)
    board.run(500)
    shot("ask4b")
    check(not board.web_read(q)[0], "a tap on another option only picks it")
    tap(233, 300)
    r = answer(q)
    check(said(r) == "The user chose: Knob e orologio", "a second tap answers: " + said(r))
    board.run(2500)
    # the user answered in the chat: the client takes the question back
    q = call("ask", question="In the chat too?", timeout_s=600, id="a-1")
    board.run(1500)
    check(board.app() == "PING", "the question is on the board")
    r = answer(board.web("PING", json.dumps({"jsonrpc": "2.0", "method": "notifications/cancelled", "params":
                                             {"requestId": "a-1", "reason": "Answered in the chat"}}),
                         "claude-code/2.1 (cli)", "2025-11-25"))
    check(r[0] == 202, "a notification has no answer: %s" % (r,))
    ends = board.log().count("ends in 10000 ms")
    check(said(answer(q)) == "Cancelled", "the question that was taken back ends at once")
    check(ends >= 2, "the notice of a question that is answered or taken back goes by itself (%d)" % ends)
    board.run(200)
    shot("chat")
    board.run(2500)
    check(board.app() != "PING", "PING closes then (now: %s)" % board.app())
    # the notice of a message goes too, when its client takes it back
    answer(call("notify", text="Name? (answer in the chat)", id="n-1"))
    answer(board.web("PING", json.dumps({"jsonrpc": "2.0", "method": "notifications/cancelled", "params":
                                         {"requestId": "n-1"}}), "claude-code/2.1 (cli)", "2025-11-25"))
    check("ends in 0 ms" in board.log(), "a message that is taken back leaves the list")
    # a question that waits for long lets the screen go off, and is there again after a wake
    q = call("ask", question="Still there?", timeout_s=3600)
    for _ in range(120):
        board.run(5000)
        if board.backlight() == 0:
            break
    check(board.backlight() == 0 and not board.web_read(q)[0], "the screen goes off while the question waits")
    tap(233, 100)
    board.run(1500)
    shot("again")
    check(board.app() == "PING", "after a wake the question is there (now: %s)" % board.app())
    tap(150, 316)
    r = answer(q)
    check(said(r) == "The user chose: YES", "and it takes its answer: " + said(r))
    board.run(2500)
    # nobody answers; the screen off before it
    dark = False
    for _ in range(120):
        board.run(5000)
        dark = board.backlight() == 0
        if dark:
            break
    q = call("ask", question="Anyone there?", timeout_s=12)
    board.run(1500)
    check(dark and board.backlight() > 0, "a question wakes the screen")
    r = answer(q, 14000)
    check(said(r).startswith("No answer in 12 seconds"), "no answer: " + said(r))
    shot("over")
    board.run(3000)
    # two questions, and the client of the first one goes
    q1 = call("ask", question="First?", timeout_s=600)
    board.run(1000)
    q2 = call("ask", new=True, question="x " * 99 + "x", timeout_s=600)
    board.run(1000)
    shot("first")
    board.web_leave(q1)
    board.run(11000)
    check(board.web_read(q1)[0], "the client of the first question goes: its request ends")
    board.run(1000)
    shot("long")
    tap(150, 316)
    r = answer(q2)
    check(said(r) == "The user chose: YES", "the second question comes then: " + said(r))
    r = answer(call("ask", question="Q", options=["one"]))
    check(r[1]["result"]["isError"], "wrong options: " + said(r))
    # the cards
    board.run(3000)
    board.open("PING")
    board.run(1000)
    shot("card1")

    def swipe(x0, x1):
        for k in range(6):
            finger(x0 + (x1 - x0) * k // 5, 233)
            board.run(30)
        board.touch([])
        board.run(200)
    swipe(330, 130)
    shot("card2")
    swipe(130, 330)
    swipe(130, 330)
    shot("connect")
    tap(233, 332)
    board.run(300)
    shot("key")
    s, why = board.state()
    check(s == T.RUN, "the firmware runs (%s)" % why)
    print("WEB TEST %s" % ("OK" if not fails else "FAILED: %d" % len(fails)), flush=True)
    os._exit(0 if not fails else 1)


if __name__ == "__main__":
    sys.exit(main())
