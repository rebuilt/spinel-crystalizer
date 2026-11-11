# The frozen String receiver of a mutating String call (iteration 917)

Date: 2026-11-11
Item: the handoff's "mutable-String block-parameter marking" rung, measured
over its two named programs.

## Hypothesis (from the handoff)

`test/iter_elem_handed_to_appender` and `test/string_concat_value_snapshot`
both stop on a block parameter that holds an `SpStr` and reaches a callee whose
emitted parameter is `String` (`gc(e__bp40)`: "expected argument #1 to 'gc' to
be String, not SpStr"), so marking the block parameter from the receiver's
element kind would close both.

## Measurement

```
bin/spinel --target crystal test/iter_elem_handed_to_appender.rb -S   # emits
crystal build --release ...
  Error: expected argument #1 to 'gc' to be String, not SpStr      (a: as described)
bin/spinel --target crystal test/string_concat_value_snapshot.rb -S   # emits
crystal build --release ...
  Error: undefined method 'concat' for String
  --> inside `sp_concat_n(r, *args)`: `d.each { |x| r.concat(x) }`
      instantiated `sp_concat_n(String, String, String)` by
      `value = sp_concat_n(frozen, "a", "b")`
```

So only ONE of the two programs is the block-parameter seam; the second is a
different seam entirely: **Crystal 1.21 removed `String#concat`**, so the
multi-argument `concat` helper cannot take a plain String receiver at all. (The
handoff's premise that both fail with "expected String, not SpStr" is wrong.)

The receiver in that program is `frozen = "frozen".freeze`, i.e. Ruby raises
`FrozenError` there:

```
$ ruby -e 'f="frozen".freeze; begin; f.concat("a","b"); rescue => e; p e.class; p e.message; end'
FrozenError
"can't modify frozen String: \"frozen\""
```

## Second measurement: what the block-parameter seam alone would buy

Hand-patching the emitted program (`def gc(e : String)` -> `String | SpStr`)
advances `iter_elem_handed_to_appender` to its NEXT seam, an unrelated one:
`sp_mut_slice(n[0_i64]?, ...)` ("expected SpStr, not (SpStr | Nil)") — the
`p`-argument nil-tolerance flag makes a nested element read `[]?` even though it
is then used as a mutating receiver. With that second hand patch the program
builds and differs from CRuby on its LAST probe only: the frozen element
`o = ["fz".freeze]` reaches `sp_str_shovel(String, x)`, which answers a copy
instead of raising `FrozenError`. So the block-parameter marking is **three
seams** for that program (marking + the nil-tolerant mutating receiver + the
frozen bit flowing through an array element into a block parameter), and the
marking alone is corpus-neutral (the program keeps its build error).

## Landed instead

The measured, single-seam half: a receiver the emitter can PROVE is a frozen
String (an inline `<string>.freeze`, or a local whose only write in its own
scope is one) raises Ruby's `FrozenError` on `concat`/`<<`, spelled inline:

```
(begin; __spfz0 = <recv>; raise FrozenError.new("can't modify frozen String: #{__spfz0.inspect}"); end)
```

Hand-patched first (`/tmp/exp/mutstr-block/p3.cr`) and byte-identical to CRuby
before the emitter change. `cr_recv_is_frozen_string` looks through
parentheses and a single-write local; a frozen String inside a container
element is deliberately not claimed (that is the block-parameter frozen flow
above).

## Result

Manifest delta is exactly one program (`test_string_concat_value_snapshot`),
which goes BUILDFAIL -> PASS. A 3-program corpus run (the target plus the two
frozen-rung canaries `test_frozen_instance_variable_set`,
`test_object_freeze_flag`) reports 3 PASS, 0 regressions. Gate green.

The other frozen-String mutation programs the grep found
(`test_frozen_string_append_guard`, `test_frozen_mutation_arg_eval_order`,
`test_string_freeze_append_chain`, `test_begin_rescue_array_body`, ...) are
still REFUSED at a different seam (`prepend` is not in the subset, `freeze` on
an Array receiver, `frozen?` on a computed String) and are untouched.

## Recorded next items

1. `iter_elem_handed_to_appender`: the three seams measured above.
2. The `p`-argument nil-tolerance flag leaking into a mutating receiver
   (`sp_mut_slice(n[0]?)`) — a real latent bug for any `p x[i][0, n]` shape.
3. Frozen-state flow through container elements to block parameters.
