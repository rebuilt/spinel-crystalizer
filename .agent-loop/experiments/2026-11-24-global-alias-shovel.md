# 2026-11-24 — the `<<`-on-a-shared-buffer bucket: second-name slice (phase n71)

Item: the mutable-String `<<` bucket — REFUSED programs whose first obstacle is
`method '<<' is not available on this receiver`.

## Census

From the driver's full run `20261123-135349` (`logs/*.emit`, and the
`SPINEL_CRYSTAL_WHYS=1` first-obstacle survey):

* **98** emitted programs print the `<<` refusal reason;
* **70** of them name it as their ONLY obstacle (the list is
  `/tmp/exp/freshcopy/sole.txt`);
* the bucket is fragmented — roughly 30 distinct receiver shapes, the largest
  single shape being 4 programs. No single "fresh copy" rung takes the bucket,
  so the turn takes one measured shape.

## Shape tried and dropped: a local bound from a FRESH COPY

`test/hash_key_from_appended_copy.rb` (the handoff's named program) binds
`word = src.byteslice(0, 3)` and then appends. With the `TY_STRING` `<<`
refusal temporarily disabled, the slice emits

    word = src.byte_slice?(0_i64, 3_i64)

— Crystal's nilable read, static type `String | Nil` — and `SpStr.wrap` has no
nilable overload, so the fresh-copy shape is a build error, not a translation.
The same holds for `src[0, 3]` / `src.slice(...)`, which all emit the `?`
spelling. Dropped: it is the parked nil-model rung, not a dispatch gap.
(`src.dup` already works: it emits `SpStr.new(src)` + `sp_mut_shovel`.)

## Shape landed: a local that is a second name for a String global

Probe `/tmp/exp/freshcopy/p2.rb`:

    $g = +"a"
    t = $g
    t << "!"
    p t           # CRuby: "a!"   (t IS $g's String; equal? is true)

Refused at HEAD, while the same program through `$g` directly already
translates (`cr_glob_spstr_recv` + `sp_glob_spstr`), and the `@ivar` twin
(`/tmp/exp/freshcopy/p1.rb`) already translates. The missing piece is only the
SECOND NAME: `t` is emitted `t = SpGlob.g.not_nil!`, so its static type is the
slot's own `(String | SpStr)?` union — exactly the type the existing
run-time-dispatched appender takes.

Landed (`src/codegen_crystal.c`):

* `cr_local_glob_spstr_bind(g, id)` — a `LocalVariableReadNode` whose SINGLE
  write (`cr_local_single_write_value`, so `count == 1`) is a global read that
  `cr_glob_spstr_recv` claims. `cr_glob_spstr_recv` already requires the slot
  to be the `String` union AND every write of that global to hand it an SpStr,
  so the local's runtime value is always the shared buffer (or nil, which the
  emitted `.not_nil!` already guards exactly as the global read does).
* the value-position `<<` arm fires on
  `cr_read_is_spstr_param(...) || cr_local_glob_spstr_bind(...)`, so the call
  goes through the same `sp_str_shovel` / `sp_str_shovel_frz` dispatch the
  parameter case uses.

Emitted:

    SpGlob.g = SpStr.wrap("a")
    t = SpGlob.g.not_nil!
    sp_str_shovel(t, "!")
    p(SpGlob.g)

`crystal build --release` + run answers `"a!"` — byte-identical to CRuby, and
`t.equal?($g)` answers true in both.

## Measured and dropped: the general local look-through in the pre-pass

A first version taught `cr_scan_is_spstr_d`'s `NK_LocalVariableReadNode` arm to
recurse into the local's single write (which would also cover a local aliased
from a mutable-String PARAMETER). Regenerating the whole-corpus manifest with
that edit in place changed **exactly one** line — the same one the narrow
predicate changes — so the general look-through is corpus-neutral today and
touches the shared mutable-String scan used by parameter typing, `dup`
emission and the `puts` rule. It was reverted; the target passes without it
(verified by building and running the emitted program from the narrow
version).

## Gain

`test/string_global_alias_mutation` REFUSED → PASS;
`bash scripts/crystal_emission_manifest.sh generate` delta is exactly that one
program (`- test_string_global_alias_mutation` → a hash). No corpus program has
another binding of this shape, so the rung is 1 PASS and 0 exposures;
regression surface measured over the 178 baselined PASSes that mention a
global plus the target.
