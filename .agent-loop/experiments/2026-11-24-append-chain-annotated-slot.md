# 2026-11-24 — iteration 41: the `<<` chain whose root is an annotated `String | SpStr` slot

## Census correction (the handoff's numbers were wrong)

The handoff (and `experiments/2026-11-24-frontier-n73.md`) repeated "106 mentions,
61 sole-obstacle" for the immutable-String `<<` bucket. Re-derived from
`/tmp/corpus-d-20261124-083824/logs/`:

* 11,161 log lines mention `<<`; **2,850** have the immutable-`String` refusal
  text from a `spinel:` diagnostic line (the earlier greps matched bare `<<` and
  counted the run's summary line, which is how 106/61 was reached);
* **2,794** REFUSED programs carry it somewhere; **only 40** have it as their
  SOLE obstacle.

The 40 are extremely heterogeneous — 8 of them are a chain over a `String` GLOBAL
(`$log << "a" << "b"`, `$g << x << y`), and the rest are near-singletons: 5
`dup`/`clone`/`*(n)` receiver, 4 `Struct`-member append, 4 hash-or-array-element
append, 3 chain over a local, 2 `ENV[k] = v`, and 2 String-mutator chains
(`squeeze! << x`). There is no dominant cluster left in the bucket; the earlier
"56 are `String#<<` at a local read" reading counted co-occurring reasons, not
first obstacles.

## The named slice was disproved before implementing

The handoff's first slice — "a memoized/lazy-init mutable-String reader
(`strbuf_writer_memoized_reader`, `strbuf_writer_lazy_init_reader`,
`scan_anchored_ivar_reader_mutate`, `str_memo_reader_increases_count`)" — is NOT an
append gap. Its first obstacles are other refusals, one program each:

| program | real first obstacle |
|---|---|
| `strbuf_writer_lazy_init_reader` | `InstanceVariableOrWriteNode` (the `@str \|\|=` form) |
| `str_memo_reader_increases_count` | same, plus the reader's `clone` |
| `strbuf_writer_memoized_reader` | `NK_CallNode` — `str.clone` |
| `scan_anchored_ivar_reader_mutate` | top-level (Object) instance variable |
| `paren_nil_string_slot_lazy_init` | `ClassVariableWriteNode` (`@@buf \|\|=`) |

So that five-program item is a lazy-init/`||=` + `clone` rung, not an append rung,
and no time was spent on it.

## The slice that was measured and landed

Probe (`/tmp/exp/n74/f1.rb`) — a chained append whose root is a PARAMETER:

```ruby
def emit(buf, label); buf << "[" << label << "]"; end
s = +""
emit(s, "ok")
p s
```

Before the change this refused at the outer `<<`: the single
`buf << "["` took the `sp_str_shovel` arm (its root read is a marked
`String | SpStr` parameter), so the outer `CallNode`'s type came back as the
union, which is neither `TY_STRING` nor `TY_STRBUF`, and the chain arm
`cr_str_append_chain_recv` only accepts `TY_LOCAL` — the chain fell through to the
generic immutable-`String` refusal.  The same shape on a GLOBAL root
(`$g << x << y`) already worked, and `f3` (`s << "b" << "c"` over a `String |
SpStr` global) built byte-identical to CRuby, which is the proof that the
`sp_str_shovel` overload set answers the chain correctly for a union slot; only
the gate was missing.

The arm reuses `cr_spstr_mutator_recv` — the exact slot-kind test (`spstr_locals`
for a top-level def-local, `spstr_params` for a parameter, `spstr_globals`,
`spstr_ivars`, the yielded-block-parameter case), which is deliberately NOT
`cr_read_is_spstr_param_slot`: the inner link of a chain may sit inside a block,
where the parameter-slot answer would make the emit spell a union `<<` on the
result and fail to type check.  A program that defines `<<` of its own keeps the
refusal (`!cr_user_method_ok`), as every other `sp_str_shovel` arm requires.

## Result

`make -j` clean. Manifest delta is EXACTLY four rows, all previously REFUSED, so
no baselined PASS re-emits and none can regress.  All four were run through the
corpus harness:

| program | before | after |
|---|---|---|
| `test_string_append_grows_in_place` | REFUSED | **PASS** (byte-identical, incl. the frozen-receiver `FrozenError` and `<< 0.chr`) |
| `test_string_param_lent_beside_symbol` | REFUSED | **PASS** |
| `test_string_shift_chain` | REFUSED | **PASS** (the serializer's repeated tail chains) |
| `test_byref_string_param_instance_method` | REFUSED | BUILDFAIL — exposure |

3 PASS, 1 exposure, 0 regressions, no new DIFF. The exposure's build error is a
different seam entirely: `p b.log.split("\n")` where `log` is a reader over a
mutable-String ivar, so the receiver is `SpStr | String` and the gated
`sp_ruby_split(s : String, …)` has no union arm.  The cheap honest close is to
widen that annotation to `String | SpStr` and take `s.to_s` inside (a split never
mutates its subject), but the helper sits in a gated prelude block, so the fix
re-emits every program that uses the helper — its own item, not this one.

Gate green: `agree=131 refuse=17 diverge=0`, inventory clean at 27 rows, manifest
ok for 9,159 at 2,346 emitted / 6,813 refused.

## Other things measured this turn (not landed)

* `ENV["k"] = v` on the Ruby path EMITS BROKEN CRYSTAL:
  `sp_hash_store_any(ENV, "k", "v")` → "expected to be Hash, not (Nil |
  String)".  Not a `<<` gap and not a refusal — an emitter bug worth its own item
  (`ENV.store(k, v)` does refuse honestly).
* `X.dup << "y"` (a chained append whose root is a `String#dup` VALUE, e.g.
  `test_string_dup_chain_shared_handle`, `test_string_mutator_chain_identity`) is
  refused: the chain's root is a value, not a slot, and `dup` of an immutable
  String is not modelled as an `SpStr` buffer.  Two programs, unsized.
* The chain arm is deliberately not extended to a hash/array ELEMENT root (four
  programs): those need the parked container-widening / nil-extension models.
