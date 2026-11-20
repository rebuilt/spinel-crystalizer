# 2026-11-20 — phase n8: the boxed IO value (landed, 1 PASS)

Item: make the boxed IO VALUE work, so `test/poly_io_value_names.rb` builds and
agrees with CRuby. Phase n7 left it `sp_box(...) : NoReturn` — the analyzer
types the program's `File` value `TY_IO` and the boxed Hash carrier has no way to
hold it.

## Hypotheses, in the order they were tested

1. **`Raw` could gain an `IO` member.** Rejected by reading, not by a run:
   `SpValue::Raw` (crystal_runtime.h:692) is the exhaustive union every fold
   matches on (`sp_truthy`, `sp_add_any`, `sp_class_of`, the `to_i`/`to_s`
   routes). A new member breaks each of them at compile time. This is the parked
   boxed-container model and the handoff forbids re-measuring it.
2. **The `SpBox(T)` wrapper is the route.** `SpBox(T) < SpObject` already exists
   (crystal_runtime.h:36) with `getter val`, `to_s`/`inspect` through
   `sp_inspect_val(@val)`, `responds_to?`, and `sp_send` → `sp_box_send`. The
   question was whether Crystal's overloads would ever *match*: it instantiates
   the generic at the ARGUMENT's static type, so `sp_box(f)` with `f : File`
   gives `SpBox(File)` and a `sp_box_send(v : SpBox(IO), ...)` arm is dead code.
   **Probe (`/tmp/opencode/n8/probe*.cr`): confirmed — the arm must be typed
   `SpBox(File)`.**
3. **Gate = the analyzer's kind.** `comp_ntype(call, "receiver", comp)` is
   exactly `TY_IO` for `f.path`/`f.readlines`/`f.rewind`, `TY_INT` for
   `File::RDONLY`, `TY_NILCLASS` for `f.close`, `TY_STRING` for `f.path`, so
   `cr_box_arg_is_io()` gates the runtime emission at the four store/box sites
   and nothing else in the corpus re-emits (manifest delta = 1 row).

## What the runtime can actually answer on Crystal 1.19.1

Probed at the EMITTED shape (a `case` whose subject is `f : File` inside a
`SpBox(File)` arm), not at the REPL — a `case` branch of union type is itself a
1.19.1 error, which is why every helper answers one concrete type:

| name | verdict on 1.19.1 |
| --- | --- |
| `path`, `to_path`, `tty?`, `pos`, `fileno`, `close` | compile |
| `readlines` | compiles; rebuilt anyway as `each_line('\n', false, true).to_a` |
| `read` (no arg) | compiles; nil at EOF, so EOF is probed with `gets` first |
| `read(n)` | compiles but returns `String::Sliced`; routed to `sp_io_read` |
| `eof?` | **does NOT compile** (Crystal says `closed?`) |
| `ended?` | **does NOT compile** |
| `stat.size` | **does NOT compile** ("undefined method for File::Stat") |

Those three are not claimed; an unhandled name raises the backend's own
`NotImplementedError` naming it (`sp_box_undefined`), never a silent answer.

## Traps found and fixed during the build

- **The ctor must not recurse.** An ungated `sp_box(v)` calling `SpValue.new(v)`
  for an IO is `sp_box(SpBox)` again → infinite recursion. The ctor emits
  `SpValue.new(SpBox.new(v))` directly.
- **`out` is a Crystal keyword** — the readlines helper's local is `lines`.
- **Emission placement.** `uses_box_io` is set during expression emission, after
  the class sweep and after `uses_box_spstr`'s block, so the gated text goes in
  the SAME tail block (next to `uses_box_spstr`), not in `cr_emit_prelude` —
  `cr_emit_prelude` runs before the program statements are walked.
- **Top-level defs forward-reference fine**: an earlier def may CALL a later
  top-level def (`sp_send_any` is emitted last and called everywhere), but not a
  later CLASS.

## Result

- Target: emits, builds, byte-identical to live CRuby over its 6-line oracle;
  **BUILDFAIL → PASS**.
- Manifest delta: exactly `test_poly_io_value_names` — its hash row changes
  (2,294 emitted / 9,159 before and after: it already emitted, it just did not
  build).
- Regression check: the 433 corpus programs that mention `File.`/`IO.` contain
  49 baselined PASSes; re-run against the rebuilt binary, **49/49 PASS**, 0
  regressions. (An intermediate run over a 61-name list showing "47 REFUSED" was
  the OTHER agent's list — a bare name is not a `test/x.rb` path, and that list
  had been replaced under me; the harness takes paths.)
- Full gate green: exit 0, agree=129 refuse=16 diverge=0, inventory clean at 34
  rows (the two OWED rows are added at the next adoption, against a fresh run).

## Ledger arithmetic (checked against the committed baseline, not remembered)

`test/crystal_corpus_baseline.txt` — adopted from run `20261120-054418` — still
reads `REFUSED` for BOTH `test_file_open_poly_mode` and
`test_poly_io_value_names`, so that run predates phase n7: PASS 2,150 /
BUILDFAIL 106 / REFUSED 6,867. n7 = +1 PASS, +1 BUILDFAIL, −2 REFUSED (r1's
claim 2,151 / 107 / 6,865 checks out); n8 = the target's BUILDFAIL → PASS.
HEAD: **PASS 2,152 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,865**.
The manifest's emitted count does NOT move (2,294): the target already had a
hash row — it emitted and failed to build — so n8 changes that one hash only.

## Concurrency hazard found on this turn

`ps` shows TWO `scripts/agent_loop.sh` alive and a second `opencode run
--agent crystalizer` session (started 12:43) handed the SAME n8 item, in THIS
checkout, while this turn was editing `src/codegen_crystal.c`. A subset run in
`/tmp/opencode/n8/subset` was overwritten mid-turn by the other session (47
REFUSED over ITS 61-name list), which briefly looked like a mass regression.
Verification was redone in `/tmp/opencode/n8mine` from a rebuild of the current
tree: target byte-identical, `--fast` gate green, manifest delta still exactly
one row. The loop's "one writer" rule is broken by the relaunched driver; the
next turn must expect foreign edits in these files and commit explicit paths,
never `git add -A`.

