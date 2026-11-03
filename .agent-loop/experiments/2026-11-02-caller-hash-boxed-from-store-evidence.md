# 2026-11-02 — the caller's hash takes the boxed spelling from the callee's store (BUILDFAIL→PASS)

Iteration 534. Frontier: the rung iteration 532's refusal exposed — make the
caller's hash take the boxed `Hash(SpValue, SpValue)` spelling when it is handed
to a parameter that stores foreign key/value kinds, then lift the refusal.

## Measurement

Iteration 532 measured the BLANKET version of this (box every poly-typed
non-empty literal): 35 programs, +3 PASS but 7 PASS→BUILDFAIL and 2 PASS→DIFF.
So the gate has to be the CALLEE'S STORE, not the literal's type.

Instrumenting the parameter for `def st(z) = (z["k"] = "v"; z)` showed the
analyzer's own evidence does not separate the two shapes:

    [bh] callee=st        ptype=poly_poly_hash pushw=0 hk=unknown hv=unknown at=poly_poly_hash
    [bh] callee=poly_poly ptype=poly_poly_hash pushw=0 hk=unknown hv=unknown at=poly_poly_hash

`st` stores into its parameter; `poly_poly` only reads it (`h.to_a`). Both
parameters are `TY_POLY_POLY_HASH` with `push_widened` clear. The discriminating
fact is therefore the callee BODY: does it store through the parameter at all?

## Change

1. `cr_scan_hash_arg_boxing` walks every call, resolves the callee scope, and for
   each argument position whose parameter is `TY_POLY_POLY_HASH` AND is stored
   into by the callee's body (`cr_callee_stores_into_param`: a `[]=` whose
   receiver is that parameter, in the callee's own scopes) marks the argument's
   spelling:
   - a non-empty hash literal (through parentheses/sequences, `cr_seq_value`)
     joins `hash_box_lits` (keyed by node id);
   - a local every one of whose writes is such a literal joins
     `hash_box_locals` and the `poly_hashes` pin, so its stores box the key and
     value and its index reads box the key — the same slot policy the empty
     `{}` pin already uses. A local with a mixed write set is left alone.
2. The `NK_HashNode` arm emits `{ sp_box(k) => sp_box(v), … }` for a marked
   literal (`sp_box(SpValue)` is the identity, so an already-boxed element is
   unaffected). The value is the caller's hash object, so the callee's stores
   stay visible — a copy would break that (iteration 170 measured it for ivars).
3. Iteration 532's call-site refusal is REMOVED: its premise ("the caller's hash
   cannot be the widened spelling") no longer holds for the shapes it named.

## Result

    $ bin/spinel --target crystal hb.rb -S      # def st(z) = (z["k"] = "v"; z)
    p(st({ sp_box(:a) => sp_box(1_i64) }))
    h = { sp_box(:a) => sp_box(1_i64) }
    p(st(h))
    $ ./hb.bin        # {a: 1, "k" => "v"} twice, exactly CRuby

Manifest delta is 5 programs, all in the typed-hash family. Over all 587
hash-named corpus programs: **1 BUILDFAIL→PASS**
(`test_hash_store_through_widened_param`) and 2 REFUSED→BUILDFAIL — exactly the
two programs 532 refused, whose refusal is now a false statement: with the
argument boxed they get PAST the call and fail at their real next seam
(`Hash(Symbol, Int64)#[]=` given an `Sp_Box`; an `Array(Int64)#push` given a
String). No PASS regression. The remaining BUILDFAILs in the family are the
method-answer / mixed-write arguments, which cannot be boxed here (a method's
return spelling is its own decision) and stay BUILDFAILs.

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,476 / DIFF 85 (0 fixable) / BUILDFAIL 313 / REFUSED 7,283** (BUILDFAIL
+1 against the adopted 312 because the two refusals named a premise that is now
implemented; they are honest BUILDFAILs again rather than a stale refusal).
