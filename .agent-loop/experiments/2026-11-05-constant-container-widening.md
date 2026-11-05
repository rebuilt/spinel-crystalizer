# A constant array/hash widened by a pushed or stored element (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 708).

## Frontier item

STATE item (2): CONSTANT array widening, the constant counterpart of iteration
703's fresh-literal lift. `test_const_path_array_push_widens`:

```ruby
module H
  L = ["a"]
  T = { "k" => 1 }
end
H::L << 64        # Ruby widens L
H::T[:s] = "v"    # Ruby widens T
```

emitted `L = ["a"]` and `sp_store_any(H::L, 64)` with `Array(String)`, which has
no matching overload (and `H::T[:s] = "v"` with `Hash(String, Int64)`).

## Implemented

Three helpers next to `cr_recv_pin_kind`:
* `cr_const_push_widens(g, leaf, init)` — a constant whose non-empty array
  literal receives a pushed element (`push`/`<<`/`append`, by LEAF name at the
  push site, covering both a bare read and a `H::L` path) whose mapped type is
  not among the literal's element types;
* `cr_const_hash_widens(g, leaf, init)` — the same for a `[]=` store on a
  constant hash whose key or value kind is foreign to the literal's entries;
* `cr_const_init_value(g, leaf)` — the constant's initializer (last write).

The `ConstantWriteNode` arm boxes a widened array literal
(`L = [sp_box("a")] of SpValue`) and marks a widened hash literal with the
existing `cr_mark_hash_box` (whose boxed spelling both sides already agree on).
`cr_recv_pin_kind` reports the constant as the boxed carrier (1/2) so stores
box and reads unbox; the branch FALLS THROUGH when neither predicate matches, so
the existing empty-literal constant pin is untouched (the first measurement
returned 0 there and regressed `test_empty_array_const` and
`test_gc_str_major_interval`; caught by the targeted subset and fixed before
landing).

## Result

`test_const_path_array_push_widens` BUILDFAIL→**PASS**, byte-identical to CRuby
(`["a", 64]`, `{"k" => 1, s: "v"}`, `["a", 64, 2.5]`, `3`). Manifest delta:
exactly ONE program. Targeted 4-program run (the target plus the three
constant-array programs) reports **4 PASS**, 0 regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
