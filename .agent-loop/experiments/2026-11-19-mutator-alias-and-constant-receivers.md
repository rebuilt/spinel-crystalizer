# 2026-11-19 — immutable-String mutation family: the reader alias and the constant receiver

## Item

The family `## NEXT` names as the big one: a receiver the emitter spells as a
plain Crystal `String` but Ruby treats as mutable is refused by name. The census
this HEAD (`1e9c73fa0`, 9,159 programs re-emitted with `SPINEL_CRYSTAL_WHYS=1`,
`/tmp/opencode/census5/`) has **79 programs whose ONLY first obstacle is that
refusal**. Bucketed by the mutator's receiver:

| receiver shape | count | example |
| --- | --- | --- |
| local bound from a call / reader | 33 | `t = c.name; t << "!"` |
| block parameter over elements | 12 | `names.each { \|s\| s << "?" }` |
| ivar (`@b << "!"`) | 4 | |
| container element (`a1[0] << "1"`) | 7 | |
| global (`$g << "!"`) | 4 | |
| method parameter (`str << "line"`) | 3 | |
| **bare constant** (`S << "z"`, `TITLE[0] = "x"`) | **2** | |
| constant PATH (`Q::SEPARATOR << "!"`) | 1 | |

## Hypotheses, and the cheapest program that discriminates each

**H1 — the alias from a reader is already the buffer; only the static gate is
missing.** The ivar slot for a mutable String is emitted as the union
`String | SpStr` and the reader returns it, so `t = c.name()` gives Crystal
`t : String | SpStr` — the same `SpStr` object Ruby's alias is. Probe:

```ruby
class C; attr_reader :name; def initialize; @name = +"ab"; end; end
c = C.new
t = c.name
t << "!"          # spinel: method '<<' is not available on this receiver
```

Confirmed: the refusal is the gate, not the value. `cr_local_write_is_spstr_reader`
(a local whose single write is a call that answers a mutable-string ivar, or a
value the emitter already spells `SpStr`) already existed but was consulted only
by the `setbyte` arm. Adding it to the may-SpStr mutator arm (the one that emits
`sp_mut_shovel`/`sp_mut_concat`, whose generic overload dispatches
`x.is_a?(SpStr)`) is one clause. Emission: `sp_mut_shovel(t, "!")`; built and
run, byte-identical to CRuby (`t` and `c.name` both `"ab!"`, i.e. the ivar).

**H2 — a constant whose declaration the emitter spells `SpStr` is a mutable
receiver.** `S = +"ab"` already emits `S = SpStr.wrap("ab")`, so the Crystal
constant holds the buffer; no mutator arm recognised the read. New predicate
`cr_const_read_is_spstr`: a `NK_ConstantReadNode` whose leaf is written exactly
once, in the reading node's own class scope, by a value `cr_value_is_spstr`
claims. It joins `cr_spstr_mutator_recv`, the central definite-mutable-receiver
predicate, so every mutator arm (`<<`, `concat`, `[]=`, `insert`, …) sees it.
Probe `S = +"ab"; S << "z"; T = +"abc"; T[0] = "x"` emits `S.<<("z")` and
`sp_mut_aset(T, 0_i64, "x")` and runs byte-identical to CRuby.

The class-scope test is what keeps `test_share_builtin_const_path` out of the
way: `Q::SEPARATOR` is a `ConstantPathReadNode`, never claimed, and a
program-level `SEPARATOR` beside the builtin `File::SEPARATOR` cannot be
captured from a same-leaf name.

## Result

Emission manifest delta (`crystal_emission_manifest.sh check`) is **exactly five
programs, all NEW-EMIT** — no already-emitted program's Crystal changed, so no
baselined verdict can move through the emitted text:

```
NEW-EMIT  test_boxed_reader_alias_after_dup          PASS       (H1)
NEW-EMIT  test_string_alias_from_reader_mutated      PASS       (H1)
NEW-EMIT  test_string_ivar_reader_alias              BUILDFAIL  (H1)
NEW-EMIT  test_scan_constant_subject_mutated_in_block PASS      (H2)
NEW-EMIT  test_array_const_aset_reaches_no_user_aset  BUILDFAIL (H2)
```

All five re-run through `scripts/crystal_corpus.sh`: **3 REFUSED→PASS, 2
REFUSED→BUILDFAIL, 0 regressions** (a refusal emitting nothing has no
baselined status to lose).

The two exposures, each measured to its next seam:

* `test_string_ivar_reader_alias` — `sp_mut_aset(c.name(), 0_i64, "X")`:
  `expected argument #1 to 'sp_mut_aset' to be SpStr, not (SpStr | String)`.
  The un-alias mutator now reaches the helper; the helper has only `SpStr`
  overloads. The fix is the iteration-893 shape (a `s : String | SpStr` arm that
  dispatches `is_a?(SpStr)`), which iteration 893 already applied to
  `sp_mut_prepend`/`sp_mut_insert`. It is NOT taken here: `sp_mut_aset` is
  emitted for every program that writes a String index, so that arm is a
  whole-family manifest change, a different measurement than this one.
* `test_array_const_aset_reaches_no_user_aset` — `LAST[0_i64] = s` on
  `Array(String)` with an `SpStr` value: the parked mutable-String VALUE model
  for a container store.

## Conclusion

Two more slices of the family are the emitter's gate, not its value model: the
reader alias and the bare-constant receiver. Both land (+3 PASS). The remaining
33 reader-alias-shaped programs split into the same `sp_mut_aset`/`insert`
union-arm piece and the container-element/global/parameter handles, so the next
item is the `String | SpStr` arm on the index-write helpers (measured size: every
`sp_mut_aset` user), then the container store.
