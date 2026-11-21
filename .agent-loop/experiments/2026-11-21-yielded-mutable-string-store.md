# 2026-11-21 — the yielded-mutable-String store (phase n30)

Item: `test/string_hash_key_block_param_store.rb` and
`test/string_hash_alias_block_param_store.rb` (both BUILDFAIL, both 15 lines).
Both failed with the same first error:

```
expected argument #2 to 'Hash(Symbol, Array(SpValue))#[]=' to be Array(SpValue), not String
```

The shape (`key` variant):

```ruby
def each_opt
  yield "a" + ""
end
options = { dirs: [] }
each_opt { |v| options[:name] = v }
options[:dirs] = options[:name]
options[:dirs] << "x"
p options                       # => {dirs: "ax", name: "ax"}
```

CRuby's answer is what makes it hard: `options[:name]` and `options[:dirs]`
hold ONE String, the value the `yield` built, and `<< "x"` is seen through both
keys. n885 measured that "the boxed carrier alone does not build, carrier plus an
unboxing `<<` arm answers `{dirs: "a"}` where CRuby answers `{dirs: "ax"`" and
parked three pieces.

## Hypothesis and probe order

Four pieces were needed, three of them new:

* (a) the receiver hash literal takes the boxed `Hash(SpValue, SpValue)` carrier,
  because the store's VALUE kind (`String`) disagrees with the literal's own value
  kind (`Array`);
* (b) `h[k] << x` on that carrier appends **in place** (`sp_shovel_boxed` already
  existed for a boxed VALUE receiver, not for the element read of a boxed hash);
* (c) `v` must be a mutable `SpStr`: the yield value `"a" + ""` is a fresh String
  Ruby builds per call, which Crystal constant-folds to one frozen String;
* (d) the store `options[:name] = v` must keep the handle — it does, once the
  carrier holds SpValues and (c) makes `v` an `SpStr`.

Hand-patching the emitted `.cr` (`/tmp/opencode/exp/n24/{key,patch,patch2,patch3}.cr`)
proved (a)+(b) alone print `{dirs: "a"}` — the append lands on a copy — and that
the yielded value is the missing mutable handle. `patch3.cr` printed CRuby's
`{dirs: "ax", name: "ax"}` byte-identically, which set the target for all four.

## Emission before the change

`bin/spinel --target crystal -S` emitted, for the key variant:

```crystal
options = { :dirs => Array(SpValue).new }        # typed Hash(Symbol, Array(SpValue))
sp_hash_store_any(options, :name, v)             # the store's own kind is poly
options[:dirs] = options[:name]
options[:dirs] << "x"                            # Array(SpValue) << String -> build error
```

so the literal is NOT the carrier and the store is a type error: piece (a) was
the real blocker, not the yield.

## What landed

* (a) `cr_scan_hash_store_boxing` + `cr_val_family_ty` / `cr_val_family_node` /
  `cr_hash_lit_value_family`: a `[]=` on a local whose single write is a hash
  literal, where the analyzer already treats the store as a poly one (the store
  arm's own evidence), the literal has one value family and the stored value's
  family differs, calls `cr_mark_hash_box(g, recv)` — the existing helper that
  marks the literal AND registers the `hash_box_locals` + `poly_hashes` pins, so
  the boxed-key read, the `sp_hash_store_any` store and the boxed element read all
  follow.
* (b) `cr_shovel_recv_boxed_hash_elem` and the `<<` arm that emits
  `sp_shovel_boxed(<element read>, sp_box(x))`. The `uses_boxed_shovel` flag and
  both helper overloads were already in the tree (an earlier phase's boxed-VALUE
  `<<`); the prelude is generated AFTER the statements, so the flag needs no
  pre-pass — measured: with a `cr_scan_boxed_shovel` pre-pass removed the emitted
  program is byte-identical and still carries both overloads, so the scan was
  dropped.
* (c) `cr_yield_arg_expr` + `cr_yield_arg_is_fresh_mut`, used by the `yield` arm:
  a one-argument yield whose expression is `<String> + <String>` with neither side
  already a handle emits `SpStr.new("a" + "")`. A `yield "x"` LITERAL is never
  wrapped (Ruby yields the same object every call), and a program's own `+` keeps
  its dispatch. The parser nests a yield's expression under an `ArgumentsNode`:
  the first version read the operator's arguments with `nt_arr(..., "args")`
  (argc 0) — the accessor is `call_args` (field `arguments`) — so the wrap silently
  did not fire.

## Disproved: the store rule without a read-side gate

The first version of (a) regressed a REFUSED program into a WRONG ANSWER.
`test/hash_poly_value_local.rb` (`h = {"int" => -9}`, then stores an Array, a
Bool, a Float, a Hash, nil and a String) is exactly the family-disagreement shape,
so it boxed — and its loop does

```ruby
value = h[key]
rendered = if value.is_a?(Array) then "array:" + value.length.to_s ...
```

which the `SpValue` slot cannot answer: it built, then raised
`undefined method 'length' for an instance of SpBox(Array(Int64))`, printing one
line where CRuby prints seven. REFUSED → DIFF is not an acceptable trade, so the
rule gained `cr_boxed_hash_reads_modelled`: every read of the hash's values must
be a store, an append (the modelled `sp_shovel_boxed`) or a value merely
rendered. A `[]`-read used as a call receiver — directly or through a local whose
single write is that read, which is what `value = h[key]` is — keeps the concrete
spelling, so that program stays an honest REFUSED (its real owner is the parked
emitted-union member list / boxed-container dispatch model). After the gate the
manifest delta is exactly the two targets, and `hash_poly_value_local` re-runs
REFUSED.

## Measurements

| set | result |
| --- | --- |
| the two targets, `crystal build --release` | build clean, run byte-identical to live CRuby and to the pinned `.expected` |
| 7-program subset (both targets, `hash_poly_value_local`, `hash_key_no_string_block_param_store`, and the n881/n918/n487 canaries `each_line_param_shared_handle`, `iter_elem_handed_to_appender`, `strbuf_local_fresh_rewrite`) | 5 PASS / 2 REFUSED — the two targets PASS, every canary holds |
| `crystal_emission_manifest.sh generate` | 9,159 programs, 2,310 emitted / 6,849 refused; delta exactly 2 rows, both hash changes, 0 emit↔refuse transitions |
| `crystal_agent_gate.sh` | green — agree=129 refuse=16 diverge=0, inventory clean at 34 rows |

`test/hash_key_no_string_block_param_store.rb` (the Symbol-key sibling) stays
REFUSED: its first obstacle is refused before emission.
