# 2026-10-28 — `equal?` landed (+6 PASS), with a poly-receiver guard for the DIFF it exposed

## Frontier

A rebuilt sole-obstacle histogram over the whole corpus (`SPINEL_CRYSTAL_WHYS=1`,
one distinct reason per program) puts `equal?` at **23 programs** — the largest
method name that maps onto a single Crystal primitive (`same?` for references,
value equality for immediates). The emitter refused it through the blanket
`gone[]` list ("Crystal's Object has no such method").

## Design

One helper, emitted only when used:

```crystal
def sp_ident(a, b) : Bool
  if a.is_a?(Reference)
    b.is_a?(Reference) ? a.same?(b) : false
  else
    b.is_a?(Reference) ? false : (a.class == b.class && a == b)
  end
end
```

`same?` gives reference identity (String/Array/Hash/user objects), the value
branch gives immediates identity (`1.equal?(1)`, `:a.equal?(:a)`, `nil.equal?(nil)`),
and the class check keeps `1.equal?(1.0)` **false** as Ruby answers, while the
cross-line arms make `1.equal?("a")` false instead of a compile error. `equal?`
was removed from the refusal list and an arm in `cr_emit_call_special` emits
`sp_ident(recv, arg)`.

## Three narrowing steps, each measured

Measured over the 23 sole-obstacle programs
(`bash scripts/crystal_corpus.sh /tmp/exp/meths/equal.txt <out> 12`):

| arm | PASS | DIFF | BUILDFAIL | REFUSED |
|---|---|---|---|---|
| no guards | 7 | **1** | 12 | 3 |
| + `cr_value_is_spstr` on both sides | 3 | 1 | 12 | 8 |
| + receiver type not poly/unknown | **6** | **0** | 14 | 3 |
| + definite-SpStr on both sides | 3 | 0 | 12 | 8 |

1. **The DIFF** was `test_box_random_argf` (`p w.map { |x| x.class }`): the
   `equal?` arm let the program build, and it then rendered `Random::PCG32`
   where CRuby says `Random` — the `.class`-in-a-block gap, a different item.
   Widening the `.class` gate to poly receivers fixed the Random line but
   exposed `ARGF` (`IO::ARGF` vs `ARGF.class`), so the widening was reverted and
   the program is kept out of the rung instead: `equal?` is emitted only for a
   receiver whose analyzer type is concrete, which is the same shape rule the
   SpValue arms already use.
2. **The SpStr guards** cost 3 PASS for 2 BUILDFAILs (a "may be SpStr" operand
   usually is not), so only the definite form was tried and also rejected; the
   poly-receiver guard alone removes the DIFF.

## Result

**6 PASS / 14 BUILDFAIL / 3 REFUSED / 0 DIFF** over the 23 rung programs. Newly
PASS (all previously REFUSED): `chained_attr_write_empty_hash`,
`empty_array_return_via_local`, `equal_p_boxed_argument`,
`issue_3227`, `raise_constant_exception_instance`, `string_shl_identity`.

The 14 BUILDFAILs are honest REFUSED→BUILDFAIL conversions and are a *cluster* of
container-method seams the refusal had been hiding, in first-error order:
`Array#fill` given an SpStr start (2), `Array(T).new` given an Array
(`mixed.dup`), `<<` on a typed array with a boxed element, `combinations`,
`map` without a block, `RuntimeError#exception`, `Hash#update` without a block,
`File#sysread`, `.size` on an `Int64 | SpStr | String` union, `unshift` with a
converted element, `equal?` on a union receiver (2), and `read before
assignment`. That cluster is the next rung: each is a one-line translation
once its program reaches it.

Manifest diff: exactly **20** programs (the 6 PASS plus those 14), reviewed by
name; emitted 1,385 → 1,405, REFUSED 6,554 → 6,534.

Expected adopted-relative counts: **PASS 1005**, DIFF 71, BUILDFAIL 321,
REFUSED 6,534 (969 + 16 + 2 + 1 + 6 + 5 + 6).

**Honest note for STATE:** the M3 count rises (307 → 321) because 14 programs
that were silently REFUSED now name their real next seam. M1 is the primary
milestone, and this rung is +6 there with zero regressions and zero new DIFFs.
