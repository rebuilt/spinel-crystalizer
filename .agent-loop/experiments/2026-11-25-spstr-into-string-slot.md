# 2026-11-25 — an `SpStr` handle stored into a CONCRETE `String` slot (iteration 79, measured, not landed)

## The family (newest run `20261125-153319`, BUILDFAIL 103)

Every member is the same build error with a different carrier:

```
Error: expected argument #2 to '<carrier>#[]=' to be String, not SpStr
```

| program | carrier |
|---|---|
| `test_hash_default_block_string_mutated` | `Hash(Symbol, String)` / `Hash(String, String)` / `Hash(Int64, String)` (five carriers, one program) |
| `test_hash_each_value_into_mutable_string_param` | `Hash(String, String)` |
| `test_scan_subject_yield_in_block` | `Array(String)#<<` |
| `test_share_stub_raise_target_handle` | `Widget#code=` |
| `test_string_handle_initialize_arms` | `K0.new(t)` — a CLASS VALUE (see below) |

The emitter's mutable-String model is right: `+"d"`, `String.new`, `s.dup` and an
escaping iterator value ARE an `SpStr`, and CRuby really does mutate the object
the container holds. The container's element type is what is wrong.

## Probe A — is `K0.new(t)` the same rung? (measured before starting)

```sh
bin/spinel --target crystal test/string_handle_initialize_arms.rb -S > x.cr
grep -n 'new' x.cr | tail -2     # 1946: k0s = [Widget, K0];  2056: ks[65_i64 + ARGV.size()].new(t)
```

The receiver is an INDEX READ OF AN ARRAY OF CLASS VALUES — the parked class-value
model, and `t.to_s` would answer `1` where CRuby answers `101` (the append happens
after the class-value array is built), so converting it to `SpStr.wrap(t)` would be
a silent wrong answer. **Out of scope** (`experiments/2026-11-24-class-value-model.md`).

## Probe B — hand-patch `test_hash_default_block_string_mutated`

```sh
bin/spinel --target crystal test/hash_default_block_string_mutated.rb -S > h.cr
crystal build h.cr   # :262 Hash(Symbol, String)#[]= to be String, not SpStr
```

Applied to a copy, in order:

1. widen every carrier: `SpDefaultHash(K, String)` -> `SpDefaultHash(K, String | SpStr)`
   (twelve sites, three different K);
2. wrap the default block's COMPUTED values: `sp_hash_store_any(hh, k, k.to_s * 2)`
   -> `... SpStr.wrap(k.to_s * 2)` (the literal stores already emit `SpStr.wrap`);
3. route the mutator reads through the runtime dispatch the emitter already uses
   elsewhere — `h[:q].<<("!")` -> `__spv = h[:q]; sp_shovel_any(__spv, "!")`
   (`sp_shovel_any(s : String | SpStr, v)` is already emitted, :2042), and
   `sp_mut_concat` / `sp_mut_upcase_bang` written for `concat` / `upcase!`;
4. the boxed default: `dv[:q].<<("!")` -> `sp_shovel_boxed(dv[:q], sp_box("!"))`.

Result (`crystal build --release`, run against CRuby's 10-line answer):
**6 of 10 lines correct**, including every plain-hash line:

```
{q: "d!?", r: "D"}          correct   (Hash.new { |h,k| h[k] = +"d" })
{"a" => "xy", "b" => "z"}   correct
{ab: "abab", cd: "cdcd"}    wrong  -- CRuby {ab: "abab!", cd: "cdcd!"}
{1 => "1-one"}              correct
{a: "m!"}                   correct
{}  /  crash                the boxed carriers: `Hash(SpValue, SpValue)`
```

## What the residue measures

The four remaining lines are NOT more type spelling. Two distinct model gaps:

- **A default-block read on a BOXED carrier answers nil.** `Log`'s ivar and `ah`
  are `Hash(SpValue, SpValue)`, and the emitter spells the read
  `(h[sp_box(k)]? || SpValue.new(nil))` — Crystal's `[]?` never runs the default
  block, so `@by[k] << s` mutates a fresh nil box and `p(@by)` prints `{}`; the
  `dv` (a boxed `Hash.new(+"d")`) read dies in `sp_shovel_boxed` on
  `SpValue.new(nil)`. **This is the same missing read the previous handoff's
  Item A described for the shared method body**: one default-safe read
  (`has_key?` ? `[]` : the reopen's `default`) serves both. `n103`'s
  `sp_gsub_hash` miss arm is the working proof of that shape.
- **`kh`'s mutation is lost through `sp_shovel_any`** — appending to the value the
  default BLOCK returned (not to a plain stored read). Its two lines are the same
  default-block read seen from the mutator side: the read must return the object
  the block stored, and here the wrap and the store order are what differ from the
  literal case.

## The helper, verified (this is what the next turn lands)

`check_default` does NOT exist in Crystal 1.19 (`undefined method 'check_default'
for Hash(Symbol, String)` — measured). What does work is a method inside n102's
`class Hash(K, V)` reopen, where Crystal's own `@block` ivar and n102's
`@sp_def`/`@sp_def_set` are both readable:

```crystal
class Hash(K, V)
  def sp_ruby_read(key) : V?
    return fetch(key, nil.as(V?)) if has_key?(key)
    return @block.not_nil!.call(self, key) if @block
    @sp_def_set ? @sp_def : nil
  end
end
```

```crystal
# probe: a plain hash, a default-block hash, a default-value hash
raw = Hash(Symbol, String).new
p raw.sp_ruby_read(:x)                                    # nil       == CRuby nil
h = Hash(Symbol, String).new { |hh, k| hh[k] = "d" }
v = h.sp_ruby_read(:q).not_nil!
h.sp_ruby_read(:q).not_nil!
p h                                                       # {q: "d"}   == CRuby {q: "d"}
dv = Hash(Symbol, String).new("z")
p dv.sp_ruby_read(:nope)                                  # "z"       == CRuby "z"
```

Built with Crystal 1.19.1 and run beside CRuby: identical on all three lines. Note
the answer is `V?`, so on a CONCRETE carrier the read's type widens — land it on
the boxed carrier (`Hash(SpValue, SpValue)`, where nil is `SpValue.new(nil)`)
first.

## Conclusion for the next turn

The family is ONE rung, and it is the rung two `## NEXT` entries have now circled:
**a Ruby-faithful default-aware hash read**, emitted wherever a hash may carry a
default (the reopen's `default`, `has_key?` guarding the raise), used by

1. the boxed carrier's index read today spelled `(h[box(k)]? || SpValue.new(nil))`,
2. a shared method body that index-reads its own parameter (n103's veto,
   `cr_index_reads_param`, can then be retired — `test_poly_aref_hash_default` and
   `test_sym_hash_default_through_poly_receiver` are refused only because of it),
3. the mutator read of a default-block hash.

Only after it does the carrier widening pay: `Hash(K, String)` ->
`Hash(K, String | SpStr)` plus `SpStr.wrap` on the stored value then turns
`test_hash_default_block_string_mutated` and
`test_hash_each_value_into_mutable_string_param` green. Landing the widening
WITHOUT the default-aware read is measured above to produce a WRONG ANSWER (six
right lines, four wrong), which is a DIFF — so the widening must not ship alone.

The `Array(String)#<<` and `Widget#code=` members were not probed this turn; the
same evidence (an `SpStr` value reaching a slot typed by the container/member pin,
the fix being the slot's element type plus the value's `SpStr.wrap`) applies, and
their reads need no default model — they are the cheaper half of the family and a
legitimate separate item.

No source change; tree at HEAD (`050e45c35`).
