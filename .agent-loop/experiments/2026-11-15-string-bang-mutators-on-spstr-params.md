# 2026-11-15 — String bang mutators on a `String | SpStr` parameter

Item from `STATE.md`'s `## NEXT`: the String BANG mutators on the mutable
`SpStr` receiver (`strip!` 5 + `upcase!` 3 + `sub!` 2 single-why programs).

## What the generic bucket actually contains (disaggregation)

Baseline-REFUSED programs that mention a String bang mutator: 212 (of the 247
that mention one). Their why-sets (`SPINEL_CRYSTAL_WHYS=1`) and the number of
DISTINCT obstacles each, with the exact refused source line from the summary
line (`spinel: FILE:LINE:`), split the family four ways:

| shape | programs | refused receiver |
| --- | --- | --- |
| A definite `SpStr` (`String.new`, `+"x"`) | 1 (`string_squeeze_empty_set`, `squeeze!` x2) | SpStr has no `squeeze!`, and the name is not in `cr_spstr_mutator` |
| B user-method PARAMETER emitted `String \| SpStr` | 3 (`each_elem_into_mutated_param` `downcase!`:6, `scan_param_subject_helper_in_block` `upcase!`:3, `scan_param_subject_same_length_change` `upcase!`:4) | no arm claims a param receiver |
| C block parameter over `split`/`lines` elements | 7 (`string_split_*` `strip!`/`chomp!`) | needs `split`/`lines` to answer `Array(SpStr)` — the parked mutable-element model |
| D global slot `(String \| SpStr)?` | 1 (`scan_param_subject_hash_keys` `$s.upcase!`:4) | the emitted slot is NILABLE, so a mutator needs a nil arm |
| other (sub! on a call receiver, a poly local) | 2 (`sub_block_value_operands`:20 `id(u).upcase!.sub!`, `strbuf_demand_value_widens_later`:19) | `cr_value_is_spstr` does not answer a call with arguments |

So the `strip!` 5 / `upcase!` 3 the survey sized are NOT one family: four of
the five `strip!` programs are the iterator-element model (C), and the three
`upcase!` programs split B/B/D.

## Discriminating probe (family B)

`test/each_elem_into_mutated_param.rb` with `s.downcase!` replaced by
`s = s.downcase` (a value-equivalent rewrite that the emitter accepts) emits
cleanly and builds; its output is **byte-identical to CRuby**, so the whole
program rests on the one mutator call. Its emitted signature is

```crystal
def allowed?(s : String | SpStr)
def allowed_dup?(s : String | SpStr)
```

i.e. `cr_scan_spstr_params` ALREADY marks these parameters; only the emitter's
arm is missing.

Second probe, the same file hand-patched to the runtime-dispatch spelling the
existing `upcase!` arm uses (`x.is_a?(SpStr) ? x.downcase! : nil`):

```
-[true, 0]      # CRuby: allowed_dup?("HTTP://a") is true
+[false, 0]     # emitted: the plain-String arm is NOT written, so the slot
                # still holds "HTTP://a" and start_with?("http") is false
```

**That is the design fact.** The prelude helpers (`sp_mut_upcase`,
`sp_mut_shovel`, `sp_mut_concat`) answer nil for the plain-String arm, which is
right only when the answer is discarded AND the slot is never read again. Ruby's
`s.downcase!` writes the object, and the slot is the object's only visible name
for a plain String, so the correct emission writes the helper's answer BACK
into the slot. The helper must answer Ruby's value — the mutated object (or a
copy of it for the plain arm) when something changed, nil when nothing did —
so that the write-back never invents a change:

```crystal
(begin __spb0 = sp_rb_downcase_bang(s); s = __spb0 if __spb0; __spb0 ? s : nil)
```

For the `SpStr` arm `__spb0` IS the receiver, so the write-back is a no-op and
the shared handle stays live for every alias; for the plain `String` arm the
slot takes the new value, which is exactly what Ruby's in-place write makes
visible through that name (aliases of a plain String stay the parked
immutable-String model).

## Landmines checked

- **Frozen bit** (iterations 916/918: `SpFrz`, `sp_str_shovel_frz`): the new
  arm requires `!g->has_freeze_call`, so a program that can freeze keeps the
  named refusal instead of silently writing a frozen String.
- **Ruby's nil-when-unchanged**: the helper answers nil when the value did not
  change, so `s = h(s) if h(s)` leaves the slot untouched — and a program that
  prints `s.strip!` gets nil, as CRuby does.
- `cr_read_is_spstr_param` asks the READ's own scope; a read inside the
  method's block needs the local's OWNER scope (the `cr_read_is_spstr_array_param`
  walk), which is why the new predicate resolves `lv->owner` too.

## Not this item (recorded for `## NEXT`)

- A: `squeeze!`/`lstrip!`/`rstrip!`/`delete!`/`tr!` on a definite `SpStr` — the
  names are absent from `SpStr` AND from `cr_spstr_mutator`; a gated helper
  (not the unconditional prelude, which would re-emit all 2,125 programs).
- C: `split`/`lines`/`chars` answering `Array(SpStr)` so a block parameter over
  it IS a mutable handle (7 single-why programs, the mutable-element model).
- D: a global slot typed `(String | SpStr)?` needs Ruby's NoMethodError nil arm.
- `id(u).upcase!`: `cr_value_is_spstr` does not answer a call WITH arguments.
