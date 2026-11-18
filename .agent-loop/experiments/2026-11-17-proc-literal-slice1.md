# `proc { }` as a first-class value — slice 1 (`->(...) { }`)

Date: 2026-11-17 (driver iteration 29)

## Hypothesis

The iteration-28 obstacle sweep found `method 'proc' is not in the Crystal subset`
the largest single-method SOLE-obstacle bucket (26 programs), so a literal
`proc { }` / `Proc.new { }` bound to a local whose every use is `.call` with the
literal's own arity can be emitted as Crystal's `->(a : T, b : T) { body }`.

Two Ruby PROC semantics have no Crystal Proc (lambda) spelling and stay refused:
**lenient arity** at the call (short binds nil, long drops the extras) and the
**non-local `return`**.

## Discriminating experiment

`test/duplicate_underscore_params.rb` reduced to its proc:

```ruby
cb = proc { |_, _, offset| offset * 2 }
p cb.call(1, 2, 21)
```

Crystal's Proc-literal parameters need an explicit type (`parameter 'a' of Proc
literal must have a type`), `Object` is rejected (`can't use Object as a Proc
argument type yet`), and `_` is not an identifier in a Proc literal
(`expecting token 'IDENT', not '_'`) — so the emitter renames a `_` parameter and
annotates each parameter with the analyzer's type. The analyzer resolves those
parameter types from the `.call` sites (`--emit-types` reports `int` for all
three; the block BODY's scope holds the binding, `comp_ntype` on the parameter
node itself answers UNKNOWN).

The hand-written shape builds and answers CRuby:

```crystal
cb = ->(__spup0 : Int64, ___dup1 : Int64, offset : Int64) { offset * 2 }
p(cb.call(1_i64, 2_i64, 21_i64))   # 42
```

## Result over the 26 sole-obstacle programs

`bash scripts/crystal_corpus.sh /tmp/proc26.txt` (the 26 from the sweep):

| arm | PASS | DIFF | REFUSED |
|---|---|---|---|
| none (HEAD) | 0 | 0 | 26 |
| `->(...)` ungated | 3 | **1** | 22 |
| + refuse a body that mutates a captured cell | 2 | 0 | 24 |
| + allow it when the cell is not handed to another method | **3** | **0** | **23** |

Gains: `test_duplicate_underscore_params`,
`test_gc_minor_byref_param_same_name_cell`,
`test_proc_body_inline_keeps_caller_renames`.

The measured trap: the ungated arm turned `test_string_param_mutate_byref` from
REFUSED to **DIFF** — not through the proc (its `w = "p".dup` is `SpStr.new("p")`
and the body's `w << "c"` is correct) but because the program's unrelated
`str = "hello".dup` handed to a mutating parameter is still emitted as an
immutable String at HEAD. A refusal is honest progress; a shipped wrong answer is
not, so the arm refuses a proc body that MUTATES a captured variable
(`<<`, `concat`, the `!` mutators, `insert`/`prepend`/`clear`/`[]=`; `[]` is
excluded) — unless the captured cell is never handed to another method, which is
what `test_gc_minor_byref_param_same_name_cell` needs (`io = +""` mutated inside
the proc only). A name-keyed check without the scope test wrongly refused it:
`run`'s `emit(io)` is a DIFFERENT `io`, so the hand-off scan compares the read's
scope to the declaring scope.

The remaining 23 keep the existing named refusal: splat parameters
(`array_eq_cross_kind`), `return`/`break` in the body (`toplevel_proc_return*`,
`ensure_dropped_exception_no_cause`, `proc_return_ensure_raise`), optional and
keyword parameters (`proc_positional_hash_user_call`), a value that escapes
through `&pr` or an ivar (`yield_param_ivar_block_rebind`,
`hash_merge_runtime_proc_beside_user_merge`), `default_proc =` (`hash_default_proc_gc_scan`),
lenient arity (`int_unbox_nil_ops`/`_sentinel`), a poly `.call` receiver
(`proc_poly_slot_object_arg_user_call`) and a call site that passes a mutable
String.
