# Ordered comparisons with a mutable-String (`SpStr`) operand (2026-12-03, iteration 37)

Assigned item: size the `expected argument #1 to 'String#<' to be String, not
SpStr` cluster, then land a gated conversion (or the existing
`sp_cmp_any`/`sp_rel_any` route) for a comparison whose operand has the
`String | SpStr` spelling.

## Sizing (measured, not assumed)

The cluster is small. Grepping the newest run's build logs
(`.agent-loop/corpus/20261203-052425/logs/*.build`) for the exact error text
gives **one** program:

```
test_share_between_handle_bound :: expected argument #1 to 'String#<' to be
                                  String, not SpStr
```

The whole `… not SpStr` slot family is **8** programs and 7 distinct seams, only
one of which is a comparison:

| program | seam |
| --- | --- |
| `test_share_between_handle_bound` | ordered comparison (`String#<`) |
| `test_env_assoc_argument` | `ENV.[]=` given an SpStr key |
| `test_hash_default_block_string_mutated` | `Hash(Symbol,String)#[]=` value |
| `test_hash_each_value_into_mutable_string_param` | `Hash(String,String)#[]=` value |
| `test_array_const_aset_reaches_no_user_aset` | `Array(String)#[]=` value |
| `test_scan_subject_yield_in_block` | `Array(String)#<<` |
| `test_share_stub_raise_target_handle` | a user setter's `String` parameter |
| `test_string_handle_initialize_arms` | a constructor's `String` parameter |
| `test_super_arg_handle_pull` | `super(v)` into a `String` parameter |

A wider grep (`undefined method '<op>' for SpStr`) adds two `Range(SpStr)`
programs (`test_srange_step_enum_roots`, `test_string_range_shared_ends_enum`)
whose failure is Crystal's own `Range#each` comparing `Int64 | SpStr` — a Range
representation seam, not a comparison arm.

So the assigned item is worth **1 corpus gain**, not the >= 3 the handoff hoped
for. It is still landed because it closes the n221 exposure and a latent build
error class, with a two-program manifest delta.

## Probes before the change

`/tmp/exp/cmp/` — at HEAD a comparable pair of mutable Strings does not build
at all, while Ruby compares the bytes:

```
s = +"a"; t = +"b"; p s < t          # CRuby: true   ; emitted: p(s < t) -> build error
p s <=> t                             # CRuby: -1     ; emitted: p(s <=> t)
```

`(s).to_s` is exactly the text Ruby's String comparison reads, and the
emitter already spells the `==`/`casecmp` neighbours that way.

## Landed

A new arm in the String-comparison chain, placed before the existing
non-String-operand protocol arms:

- fires for `<`, `>`, `<=`, `>=`, `<=>` when BOTH sides are String-ish
  (`cr_cmp_strish`: analyzer String/StrBuf, or `cr_value_is_spstr`/
  `cr_read_is_spstr`) and at least one side is the mutable spelling
  (`cr_cmp_mut_side`, which also follows a `dup`/`clone` of a buffer — Crystal's
  `SpStr#dup` is a fresh buffer, so `s.to_s < s.dup` was still a build error);
- emits `<side>.to_s <op> <side>.to_s`, so Ruby's byte comparison is what runs;
- `cr_emit_cmp_recv` also converts the receiver of the two pre-existing arms
  that take a String only (`sp_cmp_str_fail`, `sp_str_cmp_other`), closing the
  `s < 1` / `s <=> 1` shape that failed with
  `expected argument #1 to 'sp_cmp_str_fail' to be String, not SpStr`.

A non-String operand keeps the existing protocol arms untouched (Ruby's
ArgumentError / nil rules), because `cr_cmp_strish` rejects it.

## Result

`BUILDFAIL→PASS` for `test_share_between_handle_bound` — the exposure the n221
slice recorded; the ordered comparison now answers CRuby's `true/true/-1` for
the buffer pair. `test_issue_3227_container` (the one baselined PASS that
re-emits, its mixed String/SpStr container compared through the new arm) holds
PASS. The emission manifest delta is exactly those two programs, both re-run
through the corpus harness (**PASS 2 / PASS 2**). 0 PASS regressions, 0 new
DIFF, gate green (difference ledger agree=177 refuse=18 diverge=0).

Probes: `c.rb` (six comparison shapes, byte-identical), `e.rb`
(`String`-vs-`SpStr` both directions, `<=>`, `between?`, a `dup` operand,
byte-identical), `f.rb` (`s <=> 1`, `s < 1`'s ArgumentError, `1 <=> s`,
byte-identical).

## Frontiers left (measured, for a future item)

- The rest of the `… not SpStr` family is one model: the slot declaration
  should spell `String | SpStr` so the handle survives a store into a Hash/
  Array/setter/constructor/super parameter. That is the parked transitive
  annotation model (BLOCKERS row 80 (ii)); a `.to_s` copy is wrong for a
  container (Ruby stores the object) and right only for `ENV.[]=`.
- `Range(SpStr)` iteration (`test_srange_step_enum_roots`,
  `test_string_range_shared_ends_enum`) fails inside Crystal's `Range#each`
  comparing `Int64 | SpStr`; needs the mutable-ELEMENT/Range model.
