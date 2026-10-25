# 2026-10-25 — `File#reopen` on a closed handle

- Date: 2026-10-25 (iteration 23)
- Corpus key / file: `test_file_reopen_closed` (DIFF, fs-engine)
- Hypothesis: Crystal's `File#reopen` raises the right class with a different
  display name and message.
- Cheapest discriminating test: emit/build/diff the target.

## Evidence

```
Ruby:    [IOError, "closed stream"]        (either handle closed)
Crystal: [IO::Error, "Closed"]
```

Two differences: the class **prints** as `IO::Error` (Ruby prints `IOError`) and
the message is `"Closed"` (Ruby `"closed stream"`). The rest of the program
(open/write/close/delete, the rescue rendering) already agreed.

## Change

The File-to-File `reopen` form now emits `sp_file_reopen(f, g)`, a helper
appended only when used:

```crystal
class IOError < IO::Error
end

def sp_file_reopen(f : File, g : File) : File
  raise IOError.new("closed stream") if f.closed? || g.closed?
  f.reopen(g)
end
```

Subclassing `IO::Error` makes `e.class` print `IOError` while `rescue IOError`
(which the emitter maps to `IO::Error`) still catches it — no rescue semantics
change for other programs. A path argument (`f.reopen(path)`) keeps the native
form.

## Result

- Target: DIFF → **PASS** (both `[IOError, "closed stream"]` lines).
- Manifest changed for exactly two programs: the target and `test_issue_3131`
  (baselined BUILDFAIL, re-run: stays BUILDFAIL).
- 2-file subset: 1 PASS, 1 BUILDFAIL (unchanged).

## Follow-up

`f.reopen(path)` on a closed handle still carries Crystal's message/class; the
test's shape is the File-to-File form. The related BUILDFAIL is separate.
