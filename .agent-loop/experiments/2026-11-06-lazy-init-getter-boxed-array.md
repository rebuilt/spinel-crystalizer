# A bare lazy-init getter answers a naked boxed Array: assert, push, read

(iteration 798, 2026-11-06)

## Item

`test_ivar_lazy_init_push_via_inherited_getter`
(`undefined method '<<' for Nil (Array(...) | Nil)`): an inherited getter
`def errors; @errors = [] if @errors.nil?; @errors; end`, pushed through from a
subclass method.

## Measurement

Three facets, each measured in the emitted program:

1. The getter's `ret_obj_may_nil` is set (9) and its Crystal type is
   `Array(SpValue)?`; `cr_call_may_nil` did not see the INHERITED method
   (`cr_callee_scope` matches only the receiver's own class scopes), so the
   non-nil guarantee was invisible.
2. The push path neither boxed the element (`Array(SpValue) << String`) nor
   asserted the lazy-init non-nil.
3. `cr_emit_poly_call`'s boxed-dispatch seam claimed calls on the getter result
   (`f.errors.sp_send("length")`), although the value is a naked
   `Array(SpValue)`, not an `SpValue`.

## Change

- `cr_call_may_nil` falls back to `cr_method_scope_in_chain` through the
  receiver's emitted ancestry, so an inherited method's nil fact is found.
- `cr_bare_getter_boxed_array` recognises a bare or receiver-qualified
  zero-argument getter whose tail is a pinned-boxed Array ivar with a lazy-init
  `if` earlier in the body (the empty-literal pin is the boxed array).
  `cr_emit_recv` asserts `.not_nil!` for it (the body guarantees the array), and
  the push arm boxes the element (`<< sp_box(arg)`).
- `cr_emit_poly_call` treats such a getter result as a CONTAINER holder, so the
  boxed dispatch seam leaves its readers to the container arms; the
  `size`/`length` arm also accepts a may-nil user call (unless the call is
  safe-navigation, which must short-circuit).

## Result

Manifest delta 20 programs, all re-run:
`test_ivar_lazy_init_push_via_inherited_getter` BUILDFAIL->**PASS**,
byte-identical to CRuby (`2`, `name bad`, `body bad`, `2`, `a,b`, `x:y`); the
other 19 held. No PASS regression, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2).
Counts at HEAD expected: **PASS 1,709 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 219 /
REFUSED 7,197**.
