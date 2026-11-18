# instance_exec, second slice: lenient block arity and receiver ivars

Date: 2026-11-17 (driver iteration 22)
Item: E, second slice (why the other `instance_exec` programs refuse).

## Measurement at HEAD

Over the 108 `instance_exec` programs, 18 refuse on the arm's own message
(`instance_eval/instance_exec with a block this backend cannot rebind ...`).
Reading all 18: 14 read or write the receiver's instance variables, 3 take
keyword/optional/rest parameters, 1 uses numbered parameters, 1 passes a splat
argument. So the ivar piece and the arity piece are the two that matter.

## Q1: can a rebinding-free block read the receiver's ivars in Crystal?

Crystal's ivars are private, so `__spie0.@v` does not exist. The backend already
generates a per-class `sp_ivar_get(name : Symbol) : SpValue` for
`instance_variable_get` (gated on `g->uses_ivar_get`, emitted in the class body,
which is Pass 1 — before the top-level statements of Pass 2). Answer: yes, read
through it and unbox with the existing `sp_unbox_*` helpers, cheaply, when the
declared ivar kind is one of INT/FLOAT/STRING/SYMBOL/BOOL and the slot is not a
mutable-String one (the box would hold the SpStr handle). Verified end to end on
`test/instance_exec_lenient_arity`.

Two supporting measurements:

- the per-class `sp_ivar_get` emitted a DUPLICATE `when :"@v"` for
  `class BoxPlus < Box` (the analyzer copies the inherited slot into the
  subclass), which Crystal rejects. Fixed by de-duplicating the chain walk.
- a symbol spelling `:@v` is a Crystal parse error ("unterminated call"); the
  quoted form `:"@v"` is what the class body already emits.

## Q2: is Ruby's lenient block arity expressible?

CRuby probe (`ruby probe.rb`):

```
"s".instance_eval { |s| s + "!" }      => "s!"      # instance_eval yields the RECEIVER
5.instance_eval { |x| x }              => 5
[1,2].instance_eval { |a, b| }         => [1, 2]    # autosplat applies to an Array receiver too
b.instance_exec(1, 2) { |a| a + @v }   => 6         # surplus argument dropped
b.instance_exec(1) { |a, c| }          => [1, nil]  # missing argument is nil
b.instance_exec { |a| a }              => nil
b.instance_exec([10,20]) { |x, y| }    => 30        # autosplat at arity >= 2
b.instance_exec("ab") { |x, y| }       => ["ab", nil]  # a non-Array is NOT splat
```

The old emission was `->(a : T, c : T) { ... }.call(args)` and refused any
`pn != argc`. The lambda's arity is under the emitter's control, so leniency can
be implemented at the CALL SITE: pass exactly `pn` values (pad with `nil`, drop
the surplus after evaluating it). Crystal block parameters shadow outer locals
(probed: an outer `a = 5` keeps 5 across `[1].each { |a| a = a + 1 }`) and a
lambda's parameters do too, so the inline body still gets Ruby's scoping.
`->(a : Int64, c : Nil) { }` is legal and `c.inspect` answers `"nil"`.

Autosplat (`pn >= 2` with a single value) is NOT modelled: the arm refuses when
the single value's static type could be an Array.

## Q3: the receiverless call

`test_instance_exec_valuetype` refuses one step later on `sum` (a bare call:
`v.instance_exec { sum }`). Inlined at top level, Crystal resolves a bare name in
the LEXICAL scope, where the receiver's instance method is invisible. Fixed by
spelling `<temp>.name` when the receiver's class chain defines the method
(`cr_class_defines_method`); a top-level `def` is not on that chain and stays
bare, which is right because the emitted top-level def is a top-level function.

## Result

Manifest delta: exactly 6 programs (3 changed, 3 newly emitted), all of them the
arm's own. 146-program `instance_eval`/`instance_exec` subset, old vs new binary:

```
old: PASS 6   REFUSED 140
new: PASS 9   REFUSED 137
```

Exactly three gains, no other status move:
`test_instance_exec_capture`, `test_instance_exec_lenient_arity`,
`test_instance_exec_valuetype` REFUSED -> PASS, byte-identical to CRuby.

Numbered (`_1`) and `it` parameters keep a named refusal (the binding node has no
name the emitter can resolve); `test_instance_exec_numbered` stays REFUSED
instead of becoming a build error.

Next slices measured but not taken: autosplat with a statically known array
length (`test/instance_exec_autosplat` also needs the bare-call piece, now
landed, so it is one piece away), keyword parameters
(`instance_exec_kwargs`, `instance_exec_builtin_receiver_method_names`) and ivar
WRITES (`instance_eval_nil_write_result`, `instance_exec_dynamic_ivar`).
