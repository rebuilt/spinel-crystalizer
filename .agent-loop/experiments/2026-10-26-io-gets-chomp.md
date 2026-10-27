# 2026-10-26 — IO#gets keeps the line terminator; readlines

- Date: 2026-10-26 (driver iteration 25 / loop 66)
- Item: `test_io_gets_long_line` (`undefined method 'size' for Nil` +
  `undefined method 'readlines' for File`).
- Hypothesis: Crystal's `IO#gets` has `chomp: Bool = true` while Ruby's keeps
  the terminator and answers nil at EOF; the emitter's nil-intolerant branch used
  Crystal's default. The test also needs `readlines` (Crystal spells it
  `each_line`, and `read_lines` does not exist on an IO).

## Change

- `f.gets` on a `TY_IO` receiver emits `f.gets(chomp: false)` in every position;
  in a nil-intolerant position (`f.gets.size`) it appends `.not_nil!`, which is
  the same failure Ruby gives (NoMethodError on the nil) and keeps the concrete
  result type; in a nil-tolerant one (`p f.gets`) the nilable read prints nil.
  The ambient `nil_ok` flag is captured BEFORE `cr_emit_recv` (that helper
  clears it for the receiver) — without that, every `p f.gets` got a
  `.not_nil!` and crashed at EOF.
- `f.readlines` on a `TY_IO` receiver emits
  `f.each_line(chomp: false).to_a` (Ruby keeps terminators; Crystal's
  `read_lines` does not exist on `IO`).
- `gets` joins `[]`/`min`/`max` in the set of calls that receive the enclosing
  print's `nil_ok` (otherwise `p f.gets` was treated as nil-intolerant).

## Result

```
test_io_gets_long_line  BUILDFAIL -> PASS
```

Manifest changed for exactly that program; expected corpus: **PASS 905, DIFF 72,
BUILDFAIL 357, REFUSED 6,603**. The other two programs of the cluster
(`test_forward_call_param_type_inference`, `test_regexp_match_data`) need
nilable-receiver tracking for an ivar and a `match` result — separate rungs.
