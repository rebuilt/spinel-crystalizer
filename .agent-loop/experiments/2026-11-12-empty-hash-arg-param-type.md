# 2026-11-12 — an empty `{}` takes the callee's own hash signature

## Item

`test/empty_hash_arg_param_widen` (issue #397). At the iteration-954 HEAD the
emitted program annotated the callee's parameter and handed it the boxed
carrier:

```
def store_str(receiver : Hash(String, String))
  receiver[sp_box("k")] = sp_box("v")
  ...
h = store_str(Hash(SpValue, SpValue).new)
```

which stops the build on

```
Error: expected argument #1 to 'store_str' to be Hash(String, String), not Hash(SpValue, SpValue)
```

## Hypothesis

Two independent decisions disagreed, and both had to change:

1. the empty `{}` in argument position was emitted from the LITERAL's own
   analyzer type (poly ⇒ `Hash(SpValue, SpValue).new`), while the array sibling
   in the same emitter already consults the callee's parameter
   (`cr_arg_param_type`, iteration 580);
2. the flow pre-pass (`cr_scan_pin_flow`) registered that parameter in
   `poly_hashes` because the argument is a bare empty literal
   (`cr_empty_literal_kind`), which is what made the BODY box its stores —
   against the parameter's own concrete annotation.

## Measurement (three call sites, before any change)

`bin/spinel --target crystal test/empty_hash_arg_param_widen.rb -S`, inspected
by hand and then confirmed through the emitted text:

| callee | `lv->type` (analyzer) | emitted annotation | emitted argument |
| --- | --- | --- | --- |
| `store_str` | `TY_STR_STR_HASH` (narrowed from the body's String stores) | `Hash(String, String)` | `Hash(SpValue, SpValue).new` |
| `store_sym_int` | no Crystal spelling (Symbol→Int is not a `hash_tbl` kind) | *(none)* | `Hash(SpValue, SpValue).new` — correct |
| `store_mixed` | `TY_POLY` (`detect_poly_params` folds the String+Int values) | *(none)* | `Hash(SpValue, SpValue).new` — correct |

So exactly ONE of the three call sites had to move: the parameter whose kind is
completely concrete. The other two keep the boxed carrier and monomorphize from
the call site, which is why the fix is gated on a concrete K/V kind rather than
on "the callee stores into the parameter".

## Change

* `cr_arg_param_var()` — one resolver for "which callee parameter is this direct
  argument bound to" (scope + name + `LocalVar`); `cr_arg_param_type` is now a
  thin read of it.
* `cr_arg_param_hash_ty()` — the hash mirror of the array rule: the parameter's
  kind when it maps to a COMPLETELY concrete Crystal hash (`Hash(String,
  String)`, `Hash(Int64, Int64)`, `Hash(String, Int64)`, `Hash(Int64, String)`),
  and `TY_UNKNOWN` for a merge-family pin (`cr_param_is_poly_hash`), for a
  hash holding SpValues (`Hash(String, SpValue)` and friends) and for a kind with
  no Crystal spelling. The three exclusions are deliberate: those parameters'
  stores already go through the generic `sp_hash_store_any` dispatcher, whose
  boxed literals are the spelling that works.
* the `NK_HashNode` empty-literal arm emits `%.*s.new` from that kind before
  falling back to `Hash(SpValue, SpValue).new` (after the literal's OWN type,
  which stays the first answer);
* `cr_scan_pin_flow` skips the `poly_hashes` pin for that one shape: a bare
  empty hash literal argument whose callee parameter already carries the kind.

## Result

The manifest delta is exactly ONE program (`test_empty_hash_arg_param_widen`),
i.e. no other corpus program hands an empty `{}` to a concrete-hash parameter.
The program now emits

```
def store_str(receiver : Hash(String, String))
  receiver["k"] = "v"
  ...
h = store_str(Hash(String, String).new)
```

and its output is byte-identical to CRuby (`v / v2 / 1 / 2 / 7 / x`).

The other two call sites are untouched, confirming the measurement above.

## Not taken (residual, no corpus program)

A parameter whose kind holds SpValues (`Hash(String, SpValue)`) or whose V is
poly still takes the boxed argument. Its annotation and the boxed literal DO
disagree (`Hash(String, SpValue)` vs `Hash(SpValue, SpValue)`), but no corpus
program reaches that shape, and routing it needs the boxed-container model's
key conversion at every store — the same parked family.
