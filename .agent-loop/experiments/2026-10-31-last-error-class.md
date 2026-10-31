# Iteration 387: `$!.class` renders through the class shim (neutral, correctness)

## Hypothesis

Iteration 386 exposed that `$!.class` prints the RAW Crystal class name
(`SpErr.last.not_nil!.class()`), while a `.class` read on an exception LOCAL
routes through `sp_class_of_exc`. Crystal spells several exception classes
differently (`DivisionByZeroError`, `IO::Error`, `File::NotFoundError`), so the
raw read diverges wherever the class is rendered.

## Experiment

The `.class` arm's `render` flag now also fires for a receiver that is the `$!`
global read. Probes: `begin; 1/0; rescue => e; p e.class, $!.class; end` printed
`ZeroDivisionError` / `DivisionByZeroError` before the change and
`ZeroDivisionError` twice after it, matching CRuby.

## Result

Manifest delta 40 programs (every program that reads `$!.class`); a targeted run
over exactly those shows **no status change**: 29 PASS held, 1 DIFF unchanged,
10 BUILDFAIL unchanged (one of them, `test_file_pid_closed`, is the iteration-386
gain and only appears because the adopted baseline predates it). No regression,
no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

`$!.class` now answers the same Ruby class name as any other `.class` read. The
program-local `IOError` class emitted by the IO#pid helper (iteration 386) is
kept — it also carries the raise site — but the shim alone is now sufficient for
rendering.

Counts hold: PASS 1,263, DIFF 66, BUILDFAIL 289, REFUSED 6,319.
