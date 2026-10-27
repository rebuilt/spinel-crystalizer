# 2026-10-26 — multiple assignment from a non-literal value

- Date: 2026-10-26 (driver iteration 17 / loop 58)
- Item: `test_multi_assign_array_underfill` (DIFF, `crash:oob`) — the non-literal
  array-RHS rung. `a, b, c = s([10, 20])` must nil-fill `c`; Crystal's tuple
  destructuring raises on the short array.

## First attempt (reverted): String `+` with a union operand

The survey's 4-program `String#+` cluster (`"a" + text` where `text` is
`Int64 | String`, `String | Nil`, …) looked like the cheapest adjacent win.
`sp_str_plus(a : String, v)` (concat a String/SpStr, raise Ruby's TypeError
otherwise) was emitted at any String `+` whose operand is not statically a
String, plus a `class TypeError < Exception` because Crystal has no such class.

Measured on the 5 programs:

- `test_concat_print_poly_unbox`: BUILDFAIL → **DIFF** (it builds now, then dies
  on the *next* seam: `node["text"]` on a poly-hash parameter raises KeyError for
  the missing key where Ruby answers nil).
- The other 4 still fail on `String#+`: the concat is an **operator write**
  (`out += sym`), or the operand is typed `String` by the analyzer while the
  emitted call answers `String?` (a method returning a nilable ivar).

No PASS, one new DIFF → reverted. The helper is sound for the union case but the
cluster needs three separate seams; the operator-write path and the
nilable-returning-method type are their own rungs.

## Landed: a runtime splitter for the non-literal RHS

For a real multiple assignment (not the synthetic `__destr_*` parameter form)
with **no splat**, a fresh-local target list, and an RHS that is not an array
literal and not a statically scalar type:

```crystal
__sp_mw0 = s([10, 20])          # evaluated once, in order
a = sp_masgn_at(__sp_mw0, 0)    # nil-tolerant reads take T?
b = sp_masgn_at(__sp_mw0, 1)
c = sp_masgn_at(__sp_mw0, 2)
```

with

```crystal
def sp_masgn_at(x : Tuple(*T), i : Int32) forall T; x[i]?; end
def sp_masgn_at(x : Array(T), i : Int32) : T? forall T; x[i]?; end
def sp_masgn_at(x, i : Int32); i == 0 ? x : nil; end
```

The scalar overload is Ruby's "a non-array RHS is one element, the rest nil"; the
Tuple overload is what `IO.pipe` emits. A target whose every read is nil-tolerant
(the `cr_gap_read_ok` scan, extended to allow a read inside an array literal
handed to p/puts/print/inspect) takes the `T?` result; a target used concretely
takes `.not_nil!`, which raises exactly where the whole destructuring raises
today. Fresh locals only, so no existing concrete type widens.

### Regression caught and fixed

The first version had no Tuple overload. The emitted `IO.pipe()` is a Crystal
**Tuple**, so the generic overload returned the whole tuple and three baselined
PASSes (`test_io_pipe`, `test_file_read_to_eof`,
`test_share_strings_class_value_builtin_io`) became BUILDFAIL. The manifest named
them, the 19-program subset confirmed it, and the Tuple overload restored them.
The scalar overload also covers the case where the RHS is a scalar at run time.

## Result

```
test_multi_assign_array_underfill  DIFF    -> PASS
test_multi_assign_poly_rhs         BUILDFAIL -> PASS   (bonus)
```

Manifest changed for exactly 19 programs; of those, 12 are now PASS (10 were
baselined PASS, both gains included) and the 7 still BUILDFAIL were BUILDFAIL in
the baseline. Expected corpus: **PASS 894, DIFF 72, BUILDFAIL 370, REFUSED
6,601**. At the next adoption, remove
`test_multi_assign_array_underfill / crash:oob / structural` from the inventory.
