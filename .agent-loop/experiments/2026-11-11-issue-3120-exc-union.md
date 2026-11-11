# `test/issue_3120`: the begin/rescue value union, KeyError#receiver, and a stored Enumerator's `next`

Iteration 907 (loop 26), 2026-11-11.

## Hypothesis

`test/issue_3120` (baseline BUILDFAIL) is one PASS with three narrow pieces,
because Crystal's type of a `begin … rescue E => e; e end` VALUE is the union
of the body's value and the rescued exception:

```ruby
e = begin; {5 => 0}.fetch(9); rescue KeyError => x; x; end
p e.key          # 9
p e.receiver     # {5 => 0}
```

## Measurement

Emit and build the current program (no source change):

```sh
bin/spinel --target crystal test/issue_3120.rb -S > /tmp/exp/i3120/prog.cr
crystal build --release -o prog.bin prog.cr
```

First error: `undefined method 'key' for Int64 (compile-time type is (Int64 |
KeyError))` — `sp_hash_fetch` answers `V` on the happy path, so the local is a
union. Hand-patching the emitted program (`/tmp/exp/i3120/patched.cr`) showed
the three pieces and, in order, the NEXT seam after each:

1. `sp_key_any(x)` / `sp_receiver_any(x)` (a `KeyError` arm plus a
   NoMethodError arm) and a `sp_receiver` property the two Hash `sp_hash_fetch`
   overloads set to `sp_box(h)`. Ruby's `KeyError#receiver` is the object the
   failing method ran on.
2. `ex.message` on `ex = begin; e001.next; rescue StopIteration => z; z; end`
   stopped at `undefined method 'message' for Int64 (compile-time type is
   (Int64 | Iterator::Stop | StopIteration))`. Crystal's `Iterator#next`
   RETURNS the `Iterator::Stop` sentinel instead of raising, so a value-position
   `next` on a stored blockless `[1].each` enumerator must raise Ruby's
   `StopIteration` through `sp_iter_next(it, src)` — and the source is what
   Ruby answers from `StopIteration#result` (`[1]`), so the raise carries
   `sp_box(src)` into the runtime `StopIteration`'s existing `@result` slot
   (`uses_stop_iter_result`).
3. `ex.message`/`ex.result` on that union need a per-name dispatch
   (`sp_exc_message_any`/`sp_exc_result_any`): the `Exception` arm answers,
   and the non-exception member raises Ruby's NoMethodError where Crystal
   refuses the call outright.

With all three hand-patched, `./patched.bin` is byte-identical to
`ruby test/issue_3120.rb` (six lines: `9`, `{5 => 0}`, `StopIteration`,
`"iteration reached an end"`, `[1]`, `"key not found: 3"`).

Probed separately: `p typeof(begin; a.next; rescue e : StopIteration; e; end)`
is `(Int32 | Iterator::Stop | StopIteration)`, and the `Iterator::Stop` value is
RETURNED, never raised (`crystal build` of a two-line probe).

## Conclusion

Land the three pieces, each gated to the exact shape that needs it:

- `key`/`receiver` on an exception-typed receiver that is a LOCAL whose single
  write is a rescue-bearing begin (never a plain rescue variable);
- `next` on a LOCAL whose single write is a blockless `each`-family call over
  an ARRAY literal (`cr_enum_local_src`, the same shape iteration 656 uses for
  the Enumerator label) — a Range source keeps the `SpIterRange` wrapper;
- `message`/`result` on the same rescue-value local shape.

All three gates require `!cr_any_method_named`, because a begin/rescue value may
also be a user object whose own method of that name Ruby would call.
