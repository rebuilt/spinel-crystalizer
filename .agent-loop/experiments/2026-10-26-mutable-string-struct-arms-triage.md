# 2026-10-26 — mutable-String stores and Struct dispatch arms (triage)

- Date: 2026-10-26 (driver iteration 23 / loop 64)
- Items: `undefined method '[]=' for String` (2 programs) and the Struct
  `sp_box_send` arms (2 programs, `undefined method 'each' for RowB`).
- Outcome: both need a representation change and were parked with measured
  experiments; no source change.

## 1. `s[i] = v` on a mutable String

`test_container_string_index_write` / `test_nested_index_write_poly_index` write
into strings produced by `["abc"].map(&:dup)` with a boxed index:

```ruby
g = ["abc", "def"].map(&:dup)
pairs.each { |r, c| g[0][c] = "*" }
```

The failure is inside the runtime helper (`sp_hash_store_any`'s generic branch
`hh[k] = v` with a `String` receiver): the emitter chose the poly-store path
because the index is boxed, and the receiver is a plain Crystal `String`.

The pieces for a fix exist: `SpStr` (the mutable-string class) already has
`[]=` for Int/(start,length)/Range/String/Regex, and an SpStr is a reference, so
`g[0][c] = v` would mutate the array element in place. What is missing is the
producer: `String#dup` emits a Crystal `String`, and `map(&:dup)` is not tracked
as producing `Array(SpStr)`, so `g[0]` is not an SpStr at the store. Measured
sub-attempt: emitting `String#dup` as `SpStr.new(recv)` and exempting SpStr
receivers from the existing `String#[]=` refusal fixes the direct case but the
nested one needs the array's element type to be tracked through `map(&:dup)`
(`spstr_arrays`/`spstr_maybe` propagation), which the current scans do not do.
Also `SpStr#[]=` lacks Ruby's out-of-range IndexError text for `i > size`
(`"ab"[9] = "!"` must raise `index 9 out of string`), so the last case of both
tests would still diverge. Parked; see `BLOCKERS.md`.

## 2. Struct `sp_box_send` arms reference methods the emitter never writes

`test_implicit_alloc_site_escape_layout` / `..._store_specialization` fail
compiling an arm:

```crystal
def sp_box_send(v : SpBox(RowB), ...)
  when "each" then sp_box(v.val.each())        # RowB has no each
  when "each_pair" ... when "__enum_to_a" ...
```

`RowB = Struct.new(...)`; the analyzer synthesizes `each`, `each_pair`,
`each_with_index`, `__enum_to_a`, `__to_enum_each` for a Struct, while the
Crystal emitter writes only the documented Struct surface
(to_a/values/members/to_h/[]/dig/values_at/==). The arm is compiled with the
class even though nothing calls it (the arm set is documented as inert).

Measured sub-attempt: skip the arm set for `ci->is_struct`. Both programs then
BUILD, but both DIFF — their expected answers depend on the C backend's implicit
alloc-site/escape specialization, a separate divergence — so the change converts
two BUILDFAILs into two new DIFFs with no PASS and was reverted. The precise fix
(is to emit an arm only for methods the class actually emits) is a correctness
cleanup, not a corpus gain, and is left for a batch with the alloc-site model.

## Next

Take the survey's `undefined method '[]=' for String` **sibling** rung or the
`e.key` on KeyError pair; both need a small runtime feature (mutable-string
element tracking through `map(&:dup)` / a KeyError carrying its key), which the
next experiment should scope before any code.
