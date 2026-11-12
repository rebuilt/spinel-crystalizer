# Ruby-named exception classes: re-measured at the 939 HEAD, still not landable (iteration 940)

The assigned item was to re-measure the parked rescue-side rung (iteration 936)
after iterations 937-939 made three raise sites faithful: a nil call receiver
and a nil operator receiver raise `NoMethodError` through `sp_nil_recv`, and a
nil arithmetic ARGUMENT raises `TypeError` through `sp_nil_arg`.

## The prototype (implemented, measured, REVERTED)

Nothing from 936 was in the tree, so the rung was rebuilt:

- `CrGen.exc_model_mask` (one bit per modeled class) and a table in
  `cr_exception_name` that maps 12 Ruby names to themselves and records the bit:
  NoMethodError, TypeError, NameError, RangeError, RegexpError, SystemCallError,
  FloatDomainError, IOError, EOFError, `Math::DomainError`, SocketError,
  LocalJumpError. (`UncaughtThrowError` was dropped from the prototype: Ruby
  parents it at ArgumentError while the factory returns SpNamedError.)
- The gated prelude declares each modeled class under SpNamedError
  (`NoMethodError < NameError`, `FloatDomainError < RangeError`,
  `EOFError < IOError`, `Math::DomainError`, ...) with BOTH constructors --
  `(rname, msg)` for the raise helpers and `(msg)` for `raise Cls, msg` and a
  user exception class's `super(msg)`. `SpNamedError.build(n, m)` dispatches to
  the subclass by name.
- Every `SpNamedError.new(` emission site became `SpNamedError.build(` (29
  sites), so a raised builtin carries the modeled runtime class.
- The pre-existing prelude declarations of `TypeError`/`NoMethodError`/
  `RangeError`/`NameError` are skipped when the mask already declares that
  class (otherwise Crystal rejects the duplicate with a superclass mismatch).

Probe: `test/array_each_nil_receiver_raises` (one of the 936 DIFFs) now builds,
catches `NoMethodError` and prints CRuby's answer byte-identically.

## Measurement over the 199 sole-obstacle programs

`bash scripts/crystal_corpus.sh /tmp/exc199/list.txt /tmp/exc199-rung 16`

AT HEAD (without the rung): **199 REFUSED** (`/tmp/exc199-head/results.txt`).

With the rung:

```
PASS 11   DIFF 36   BUILDFAIL 108   REFUSED 23   HANG 0   (199 programs)
```

The raise-side slices did help (iteration 936: 5 PASS / 37 DIFF / 131 BUILDFAIL /
1 HANG), but the trade is still 11 gains against 36 silent divergences.

Per-class (a program may rescue more than one class):

| class | PASS | DIFF | BUILDFAIL | refused |
|---|---|---|---|---|
| NoMethodError | 5 | 20 | 69 | 6 |
| TypeError | 3 | 10 | 35 | 1 |
| NameError | 0 | 2 | 9 | 4 |
| RangeError | 1 | 3 | 0 | 4 |
| RegexpError | 2 | 2 | 0 | 0 |
| others | 0 | 3 | 5 | 0 |

## Why the DIFFs are still there

The exception class was only the FIRST refusal. Behind it sits the next
unmodelled semantic, and the rung converts an honest refusal into a wrong
answer. Reproduced:

`test/elem_read_past_end_nil.rb` reads a typed array past its end and rescues
`NoMethodError`:

```sh
bin/spinel --target crystal test/elem_read_past_end_nil.rb -S > p.cr   # builds now
./p.bin     # Unhandled exception: Index out of bounds (IndexError)
# CRuby: undefined method 'x' for nil ...
```

The emitted `a[9]` is Crystal's `Array#[]`, which RAISES where Ruby answers nil
(the parked nil-extension element model). Same shape for the boxed-transform and
Range/String-comparison DIFFs: each is a parked representation rung, not a
rescue-mapping bug.

## Conclusion

Still negative: 36 `REFUSED -> DIFF` (18% of the list) for 11 gains. Per the
loop's rule ("honest refusal is progress; a hidden divergence is not") the rung
stays parked, now with the raise-side work already banked (it is what moved 5
PASS to 11 and removed the HANG). The unblock is unchanged in kind: the next
seams behind the exception class must become faithful (or named refusals) before
the rescue mapping can be claimed. Parked in `BLOCKERS.md` with these numbers.
