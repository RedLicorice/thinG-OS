# Instructions for coding agents

These rules are for each coding agent (Claude Code, OpenCode, Codex and others) that works for the maintainer of
thinG OS. A person or an agent from outside sends a pull request: [CONTRIBUTING.md](CONTRIBUTING.md) tells how. For the
code standard, the checks and the contracts, CONTRIBUTING.md holds for all. When the two files do not agree on how the
work gets into `main`, this file is correct.

## 1. From the task to `main`

- Finish the task end to end: the code, the tools, the apps that use it, the tests and the docs. Then merge it into
  `main`, push it, and remove the branch and the worktree. No pull request is necessary.
- Work on a branch in its own worktree, from a fresh `main` (`feature/`, `fix/`, `docs/`, `chore/`). Another agent can
  work at the same time: leave its branches, worktrees and changes alone. `git worktree lock` protects your worktree.
- Merge only when the checks of section 3 pass. Rebase on `main` first when it moved on. For the ABI, use the next free
  rev.
- `boards/` and `apps_gos/` are git submodules with their own repos: commit and push them first, then this repo.
- Never force-push `main` and never rewrite its history. Never write to a repo of another account (TFN OS too).
- A new name of the ABI needs no issue. Tell the maintainer about it in the report. A name never goes away.
- Publish a firmware or an app of the store when the task asks for it, from `main`, after a test on a board.

## 2. What must never go into a commit

The repos are public. Stage the files by name, and read the staged diff (`git diff --cached`) before each commit.

- No passwords, tokens, keys, WiFi names, home IP addresses or private paths.
- No flash dumps, logs, build output (`build*/`) or `sdkconfig*` (only the `sdkconfig.defaults*` files are in git).
- No fonts, music, pictures or game data without an open licence (CONTRIBUTING.md section 10).
- No real name and no private email address: use the no-reply identity of GitHub as author and as committer.

## 3. The checks

- Before each merge: `python3 tests/ci_local.py --quick` (clang-format 22.1.8).
- After a change of shared code: also `python3 tests/golden/run.py`, `python3 simulator/smoke.py --headless`, the fuzz
  (`sh tests/host/build.sh`, then `fuzz349.exe 300 1`, `fuzzs3.exe 300 1` and `fuzzwt.exe 300 1` in `tests/host/`), and
  a firmware build of each kind that the change touches.
- The simulator does not replace a board. When a board is there, test on it (USB or an update over WiFi), and leave a
  good build on it.
- Report what you tested and what you could not test. A fault that you did not repeat is not proven: say so.

## 4. The boards

- Touch only the board of the task.
- What is special for one board goes into its driver and its options in `boards/<kind>/`. Shared code tests
  capabilities, not board names (CONTRIBUTING.md section 7).
- An optional feature has no effect when it is OFF: its code compiles out, and the other boards stay as they are.
- Before a change of a web handler, an `/api` answer, the update, the app files or a console command, find each tool
  that uses it (`site/`, `sdk/tools/`, `tests/contracts/`, the companion app), and keep it working.
- **Ask the maintainer first** for a step that nobody can undo: eFuses, secure boot, flash encryption, the ROM download
  mode, the bootloader, the partition table, a move of NVS (CONTRIBUTING.md section 9).

## 5. Where things are

- `README.md`: the tour of the project. `docs/`: the docs of the OS. `sdk/`: the app SDK (`sdk/docs/howto.md` tells how
  to make each kind of app).
- `main/`: the OS. `main/tfn/`: the public API headers. `libs/<module>/`: the code that more than one app uses.
- `boards/<kind>/`: the driver and the capabilities of each board. `apps_gos/<app>/`: the apps of thinG OS.
  `apps/<app>/`: the apps that come from TFN OS.
- `main/apps.json` is the one list of the apps; `main/apps_gen.py` makes the other lists from it (do not edit those by
  hand). A new app: a new folder, one entry in `main/apps.json`, and a `store.json` with the store text
  (`sdk/docs/store.md`).
- `simulator/`: the desktop simulator. `tests/`: the checks.
