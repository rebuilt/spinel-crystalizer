# Keyword-hash follow-ups and `Hash.new(default)` measured (no source change)

Date: 2026-11-05 (iteration 718).

Follow-ups to iteration 717's rung were measured; none gained a PASS alone.

## 1. Boxed merge argument (the 717 exposure)

`test_polypoly_hash_assoc_to_proc`'s `h.merge!(foo: :bar)` on a pinned
Hash(SpValue, SpValue) fails because Crystal cannot merge a concrete
`Hash(Symbol, Symbol)` into the boxed hash. An arm that re-emits the argument's
pairs through `cr_emit_boxed` (`h.merge!({ sp_box(:foo) => sp_box(:bar) })`) was
implemented and measured: the merge error is GONE, and the program's next seam is
`undefined method 'assoc' for Hash(SpValue, SpValue)` (Ruby's `Hash#assoc` has no
Crystal form; the existing `sp_assoc_any` handles Arrays only). Manifest delta
was exactly that one program and it stays BUILDFAIL, so it was reverted — the
argument boxing belongs to the same rung as `assoc`/`rassoc` on a boxed hash.

## 2. Merge with a conflict BLOCK (`hash_merge_block_value_widens_user_merge`)

`m.merge("a" => 2) { |k, o, n| "s#{o + n}" }` needs the hash to widen to the
block's answer type; Crystal's `Hash#merge` requires the block to return `V | W`.
The measured fix is the "boxed merge-block value model" already parked in
BLOCKERS: a runtime `sp_hash_merge_any` over Hash(SpValue, SpValue) with boxed
pairs and a boxed block result. Not attempted (needs a gated helper and a full-run
adoption).

## 3. `Hash.new(default)` in value position (53 programs, 24 sole-obstacle)

Sampled programs (`hash_fetch_block_int_min`, `hash_local_widened_past_initializer`,
`class_var_builtin_new`): the K type is known only at the USE sites
(`Hash.new(9)[:missing]`, a caller's `h["k"] = "v"`, `e.fetch(5)`), never at the
constructor. Typing the constructor would require back-propagating key kinds from
every read (and boxing otherwise), i.e. the boxed-default-hash / store-plumbing
rung the constructor's own comment already names. Not bounded.

## Other positional keyword-hash shapes

`File.read(path, encoding: …)` (`file_read_utf8_options`, 3 obstacles),
`gsub(re, hash)` (`interp_regexp_arg_runs_once`, then `SpStr#sub`),
`Process.spawn(..., out: …)` (class-value `spawn`): each has at least one more
unrelated seam, so gating the keyword-hash emission to those names would only
create exposures.

Gate: green at HEAD with no source change.
