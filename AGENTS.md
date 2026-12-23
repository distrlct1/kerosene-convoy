# AGENTS.md

## Project
Convoy & Escort is a native C++17 Kerosene Addon API 1.3 plugin (`.asi`) for GTA VI `v1.0.2.1` offline story mode.
It gives Kerosene users configurable vehicle convoys, armed escorts, chauffeurs, and bodyguards without switching menus.
Keep callbacks under 5 ms, follow clean-room MIT boundaries, and avoid modifying upstream SDKs.
Current version: v0.0.1.

## Engineering Ownership
1. User role: The user is a non-programmer who directs the app, states high-level goals, and reports bugs or misbehavior.
2. Agent role: Own all coding, debugging, reverse-engineering, and diagnostic data collection.
3. Zero user debugging: NEVER ask the user to debug, copy log handles/IDs, edit `ViceConsole.run`, or Run console probes—even if docs mention console tools.
4. Automate first: Default to automated scripts (`selftest.exe`, capture scripts, or built-in mod logging) to collect debug data.
5. Manual test limit: Ask the user to Run a live test ONLY when scripts cannot observe UI or visual feel. State why in one sentence and limit steps to normal player actions.
6. NEVER guess undocumented native flags, driving styles, or task mechanics when live traces or SDK reads reveal Rockstar's real calls.
7. Before you Create or Update game AI code, Verify whether GTA VI has the behavior and decode its real native calls first.
8. Push back directly if a requested approach is a dead end or if a better native mechanic exists.

## Commands (Harness Entry Points)
- Build: `cmd /c build.bat`
- Single test: `build\selftest.exe` (offline unit suite; no per-file runner exists yet)
- Lint: None configured (MSVC `/W3` runs during build)
- Typecheck: `cmd /c build.bat` (MSVC C++17 compilation)
- Full suite: `powershell -ExecutionPolicy Bypass -File scripts\verify.ps1` (runs UI boundary check, build, `build\selftest.exe`, and 4 Kerosene export checks in one pass)

## Verb Dictionary (ASD-STE100)
Write all code comments, `/docs/` edits, and handoffs in Simplified Technical English.
- Use active voice. Use imperative mood for steps.
- Max 20 words per procedural sentence. Max 25 words per descriptive sentence.
- Use one verb per action. Do NOT swap synonyms:
  - `Create` (not build/scaffold/spin up)
  - `Read` (not inspect/examine/check out)
  - `Update` (not tweak/adjust/revise)
  - `Delete` (not remove/drop/purge)
  - `Run` (not execute/invoke/trigger)
  - `Verify` (not double-check/ensure/validate)
  - `Stop` (not halt/abort/wrap up)
- Do NOT write filler, apologies, praise, or restatements.

## Hard Boundaries
- Scope reads strictly to files required for the task.
- Ignore build outputs, caches, lockfiles, and logs.
- Filter noisy command output. Keep only failing lines and error codes.
- NEVER commit secrets, API keys, or `.env` values.
- NEVER add dependencies, change public APIs, or run destructive commands without approval.
- NEVER refactor code outside the requested task.
- Cap fix-retry loops at 3 attempts. If still failing, Stop and report the root error.
- Stop after completing the requested task.
- Keep one cohesive job per file; UI files (`ui_menu`, `hud_widgets`, `order_input`, `ui_strings`) must handle UI only via `ConvoyController` (zero natives, INI I/O, or `EntityRef`).

## Two-Lane Execution & Git Rule
- **Auto-Run Lane (default)**: Read internally -> Update files -> Run `scripts\verify.ps1` -> deploy only if `src/` changed -> commit and push to the working feature branch on green.
- **Audit-First Lane (read-only exceptions)**: Use for unverified APIs/natives, real product forks, or unknown bugs.
- **Main branch guard**: Never auto-merge into `main` without explicit user approval.

## Harness Gate (Before Reporting Done)
1. Run `build\selftest.exe` after EVERY build (wired into `build.bat`). No build or fix is done until tests pass.
2. Print a short pass/fail summary (test count, failed names, error line) after each build.
3. Default to automated scripts for all checks, calls, and data collection.
4. Ask the user for a manual in-game test ONLY when a script cannot verify it, and state why in 1 sentence.
5. Update `tests/selftest.cpp` in the same change whenever a build modifies untested code paths.
6. Do NOT claim success without fresh command output. If a check cannot run, state `NOT VERIFIED:` and explain why.

## Known Gotchas (Add only after real agent misses)
- Define `NOMINMAX` before `<windows.h>` to prevent `std::min`/`std::max` macro collisions.
- Kerosene bundled `natives.h` omits `SET_VEHICLE_SIREN`; call `0x1B9107B9A2DDFF65ull` via `vh::invoke`.
- Use `;` instead of `&&` in Windows PowerShell 5.1 commands.
- Call `api->spawn_vehicle` and `api->spawn_ped` only inside `post_job` worker fibers.

## Doc-Sync Gate (Mandatory After Every Code or Config Change)
- Rule: No code or config task is complete until `/docs/architecture.md`, `/docs/progress.md`, and `/docs/activeContext.md` are checked and updated.
- Proof required: Every final report MUST include `git diff --stat docs/`. If no doc changed, print `DOCS UNCHANGED: <exact 1-line reason>`.
1. Update `/docs/architecture.md` if you add, delete, move, or repurpose any file, module, interface, or data flow. Keep the "What Does What" table accurate.
2. Update `/docs/progress.md` with concise bullet changes (no narrative logs).
3. Update `/docs/techContext.md` only if dependencies, commands, env var names, or external limits changed.
4. Create `/docs/decisions/XXXX-<topic>.md` only when choosing between major approaches.
5. Overwrite `/docs/activeContext.md` with current state and next step (keep under 30 lines).

## Handoff Protocol (How to Create a Handoff File)
Generate a handoff when: (a) a milestone/version finishes, (b) context approaches 60% full, or (c) the user requests a handoff or fresh-start switch.
1. Read `/docs/handoffs/_TEMPLATE.md`. Follow its sections verbatim.
2. Create `/docs/handoffs/<version-or-YYYY-MM-DD>-<short-topic>.md` (keep under 80 lines).
3. Update `/docs/handoffs/LATEST.md` to contain ONLY the path to the new file, date, and 1-line summary.
4. Include exact file paths, what each changed file does, verified vs unverified checks, architecture deltas, and ONE concrete next step.
5. Do NOT paste full diffs, raw logs, or code blocks over 15 lines. Reference file paths and line ranges instead.
6. Verify `/docs/architecture.md` and `/docs/activeContext.md` match the handoff before finishing.

## Context Index (Lazy-Load ONLY — Do NOT Read All Upfront)
- Fresh-start pointer: `/docs/handoffs/LATEST.md`
- Handoff format rules: `/docs/handoffs/_TEMPLATE.md`
- What does what & data flow: `/docs/architecture.md`
- Live task state: `/docs/activeContext.md`
- Feature status & bugs: `/docs/progress.md`
- Scope & non-goals: `/docs/projectbrief.md`
- Stack, commands, env names: `/docs/techContext.md`
- Past architectural decisions: `/docs/decisions/`
- Phases 5-7 roadmap (Read only when planning or starting Phases 5-7): `/docs/roadmap_spec.md`
