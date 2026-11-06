# The plain-class local-literal cast rung: SpStr keys and boxed equal?

(iteration 765, 2026-11-06)

## Item

The measured remainder of iteration 763: widening the local-literal element
cast from Struct elements to every user object measured 3 more gains but
exposed `test_poly_reader_box_key` as a DIFF. That program's two seams were
measured and closed here.

## Measurement (in order)

1. `node.name` is read through a UNION receiver (`node = nodes[i % 4]`), and
   the emitted reader is `String | SpStr` while the analyzer types it String.
   `env[node.name]` therefore missed: Crystal's `Hash#[]?` is UNTYPED, hashes
   the SpStr identically, and then compares it by identity → nil. Ruby copies a
   String key on insertion and compares content. Repro: `s = Var.new(String.new("x"))`
   + `h = {"x"=>1, "f"=>2, 3=>4}; p h[s.name]` answered `nil` (Ruby `1`).
   A `case key when SpStr then key.to_s else key end` at the hash read answers
   Ruby's value.
2. After that, the program reached
   `kept[2].equal?(nodes[0].name)` and raised at run time: the boxed receiver
   routed `.equal?` through `sp_send`, which has no such arm. `sp_ident`
   already sees through one boxed side and answers Ruby identity, so the boxed
   receiver is routed there.

## Change

- `cr_fresh_literal_elem_ty`'s local-literal cast now accepts every user-object
  element (the struct-only gate is gone; the structural-mutation guard stays).
- A hash index read (`[]`, one argument) whose key kind is String — or may be a
  mutable SpStr (`cr_value_may_spstr`, `cr_call_returns_spstr_ivar`, or a
  static `TY_STRING`) — converts a run-time SpStr key with `to_s` through a
  single-evaluation `case`, for any hash receiver.
- `equal?` on a boxed receiver is emitted through `sp_ident` instead of the
  boxed-method dispatch.

## Result

Manifest delta 77 programs, ALL re-run (0 skipped, 0 errors): **4 BUILDFAIL→
PASS** — `test_poly_append_reader_no_args`, `test_poly_binop_arm_fills_default`,
`test_poly_reader_box_key`, `test_user_method_shared_builtin_name`; the other 73
held PASS or BUILDFAIL. No PASS regression, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2).

Counts at HEAD expected: **PASS 1,679 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 239 /
REFUSED 7,208**.
