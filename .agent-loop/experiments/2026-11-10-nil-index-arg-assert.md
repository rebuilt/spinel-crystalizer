# `test_paren_arg_fresh_element_shared` — a nil-tolerant index read at a callee's receiver use (iteration 14 / 895)

## Hypothesis

The handoff item (`test_nilclass_bool_ops_conversions`) measured as a five-seam
program (see `2026-11-10-nilclass-bool-ops-parked.md`). The BUILDFAIL survey's
singleton tail then named this program:

```
1  undefined method 'size' for Nil (compile-time type is (…))  (e.g. test_paren_arg_fresh_element_shared)
```

Hypothesis: the argument is a nil-tolerant `[]?` read whose value is USED, and
the callee's parameter Crystal monomorphizes is instantiated `T | Nil`, so the
callee body's `.size` does not compile — the same shape iteration 885 fixed for
a maybe-nil CALL argument, one step earlier (an index read).

## Commands

```sh
bin/spinel --target crystal test/paren_arg_fresh_element_shared.rb -S > /tmp/exp/cand/pa.cr
crystal build --release -o /tmp/exp/cand/pa.bin /tmp/exp/cand/pa.cr
#   Error: undefined method 'size' for Nil (compile-time type is (String | Nil))
ruby test/paren_arg_fresh_element_shared.rb    # the reference
```

Emitted argument (a parenthesised statement sequence whose tail is the read):

```crystal
show((n += 1_i64
x.lines(chomp: false)[0_i64]?
))
```

Hand-patch: append `.not_nil!` to each of the five `…]?` argument tails.
Result: the program builds and its output is BYTE-IDENTICAL to CRuby (> diff).

The `?` comes from the discarded-statement arm of `cr_emit_stmt`, which sets
`nil_ok = 1` for a `[]` statement that is not `g->tail_value`. That is CORRECT
here: the paren's value is used, and Ruby answers nil for a miss, so the read
must be `[]?`; what is missing is the assertion at the one place where the
value's type is made definite — the callee.

## Change

- `cr_body_uses_local_recv()`: a depth-limited walk asking whether a body uses a
  parameter as a method RECEIVER (skipping the names NilClass answers —
  `nil?`/`to_s`/`inspect`/`is_a?`/… — and a safe-navigation call).
- `cr_arg_is_index_read()`: a single-index `[]` read (not a slice), looking
  through a parenthesised sequence to its tail statement.
- `cr_emit_arg1()`: when such a read is an argument at a parameter the emitter
  does not spell nilable, and the callee's body calls a method on that
  parameter (and does not nil-TEST it), emit `(<arg>).not_nil!` — the same
  assertion `cr_arg_needs_nn` makes for a maybe-nil call.

Ruby's answer when the miss really is nil is `NoMethodError` inside the callee;
the assertion raises `NilAssertionError` at the call. Both are a non-zero abort
with no stdout, the same trade-off iteration 885 accepted for a maybe-nil
argument.

## Result

Manifest delta: exactly 16 programs, all re-run through the corpus harness
(`scripts/crystal_corpus.sh`) against the baseline:

- `test_paren_arg_fresh_element_shared` BUILDFAIL -> PASS (byte-identical);
- `test_string_append_boxed_integer` BUILDFAIL -> PASS (iteration 894's gain,
  whose baseline row is stale);
- the other 14 unchanged (9 baselined PASSes held, 5 BUILDFAILs held).

Zero PASS regressions, zero new DIFF.
