# Top-level instance variables (n160)

## Hypothesis

Ruby's top-level ivars live on the `main` object. CRuby probe
(`/tmp/exp/topivar/p1.rb`):

```ruby
def f = @x
@x = 1
p f          # 1
p @x         # 1
@y = nil
p @y         # nil
def g; @y = 5; end
g
p @y         # 5
```

So a top-level ivar is ONE slot shared by the top-level statements and every
top-level `def` (self is main in both). The analyzer already models this: it
registers them on the `Toplevel` pseudo-class (`c->toplevel_class`, the same
slots the C backend emits as `civ_Toplevel_x`), and the emitter's
`cr_refuse_ivar_context` names every read/write in a scope with
`class_id == -1`.

The emitter already has the `main` object for top-level `self`:
`class SpMain` + `SP_MAIN = SpMain.new` (`uses_main_object`). Putting one
accessor pair per top-level ivar on `SpMain` is therefore the cheapest
faithful spelling.

## Measured slot kinds (the analyzer's Toplevel ClassInfo)

Instrumented `CR_TL_IVARS=1` over the ten sole-obstacle programs, then removed:

```
container_literal_through_sequence  @iv poly_array
toplevel_ivar_empty_constructor     @iv str_str_hash @c str_int_hash @a poly
                                    @s poly @cap sym_poly_hash
                                    @blk poly_poly_hash @m poly
ivar_type_per_owning_class          @threads int
dynamic_new_toplevel_ivar           @top poly_array
empty_array_literal_splat           @i poly_array
yield_block_tail_clear_store        @a poly_array
string_lent_ivar_rebound            @x strbuf ssh=1
enum_chain_return_value             @s strbuf ssh=1 (write is a plain literal)
safe_nav_int_into_nullable_slot     @y int nint=1
poly_fetch_block_param_after_read   @i int
```

`ssh=1` is the shared-mutable String mark; it is NOT the same as "the writes
hand it an SpStr" (`@s = "xyz"` marks the slot shared but is a plain literal),
so the gate tests the WRITE values (`cr_tl_ivar_writes_plain`) instead of the
mark. That difference alone is what makes `enum_chain_return_value` claimable.

## Conclusions

- One slot model lands: `class SpMain` accessors `sp_ti<i>`, typed from the
  Toplevel ClassInfo, concrete kinds nilable, poly containers as
  `Array(SpValue)` / `Hash(K, SpValue)` with `sp_boxed_arr` on the store.
- Claims 13 emitted programs in the whole corpus (manifest delta exactly 13):
  **10 REFUSED→PASS**, 2 REFUSED→BUILDFAIL exposures, 1 neutral re-emission.
- Two divergences the rung exposed were closed rather than shipped:
  - `x&.to_i` / `x&.to_f` on a poly receiver dropped the safe navigation
    (`sp_to_i_any(nil)` is 0). Both now sit inside `try`.
  - `s, t = *[], "only"` emitted `t = __sp_mw0[1]` (IndexError) where Ruby
    answers nil: a splat in a literal-RHS masgn now reads its targets with
    `[i]?`.
- Still refused on purpose: a slot with a poly/unknown kind (no Crystal
  declaration; `toplevel_ivar_empty_constructor`), a shared-mutable String
  WRITE (`string_lent_ivar_rebound`), or/and/operator writes, multi-assign
  targets, and any program with an `instance_eval`/`instance_exec` block.

Residual seams for later turns (both are REFUSED→BUILDFAIL exposures, and both
are pre-existing, unrelated to main's slots):
`container_literal_through_sequence` needs the literal-widening scan to follow
a multi-statement parentheses sequence; `poly_fetch_block_param_after_read`
needs a Hash-or-Array `fetch` with a foreign key kind.
