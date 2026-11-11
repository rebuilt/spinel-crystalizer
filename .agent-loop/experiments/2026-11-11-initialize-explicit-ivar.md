# 2026-11-11 — `this 'initialize' doesn't initialize instance variable '@x'`

Item: the five-program cluster the survey over run `20261111-060621` named:
`test_issue229_uncalled_cls_method` (`@v` of `Base2`, `Leaf < Base2`),
`test_inherited_factory_poly_param_narrow_attr` (`@id` of `Base`, `Article <
Base`), `test_ivar_recv_before_boxed_index_user_brackets` (`@lut` of
`Holder`), `test_array_push_stmt_ivar_set_by_name` (`@hand` of `Reel`) and
`test_value_class_self_call_in_initialize` (`@a` of `Tile`).

## Measurement 1 — which `initialize`, which fix

Emitted each program (`bin/spinel --target crystal emit | crystal build`) and
read the diagnostic. The five fall into TWO shapes, not one:

- **A. an inherited ivar the subclass's own `initialize` never assigns**
  (`issue229`: `Leaf#initialize(x)` assigns `@x` only; `inherited_factory`:
  `Article#initialize(id) = self.id = id`, which Crystal cannot see through the
  setter — a *setter* write is not an ivar write to this analysis). The error
  names the ivar's OWNER and the subclass.
- **B. a cycle: the initialize value's Crystal type depends on the class being
  complete**, so Crystal cannot type it, calls the ivar uninitialized, and
  STOPS scanning the rest of the body (`value_class_self_call`: `@a =
  self.size(n)` then `@b = (x = size(n+1); x)` — the second, innocent line then
  fails too; `array_push`: `@hand = Hand.new(self)` where `Hand` declares
  `@owner : Reel`; `ivar_recv`: `@lut = sp_box([Idx.new(self), 0][0].as(Idx))`).

Minimal reproductions (Crystal 1.21.1):

```crystal
class T; @a : Int64
  def initialize(n); @a = self.size(n); end   # FAILS
  def size(x); x; end; end
# vs.
  def initialize(n); @a = size(n); end         # compiles
```
`@a = self.size(n).as(Int64)`, `v = self.size(n); @a = v`,
`@a = begin; h : Hand = Hand.new(self); h; end` and a top-level
`def sp_new_hand(o : Reel) : Hand` all still FAIL. A bare call wins over a
same-named top-level def (`def size` at top level + a class `size` → the class's
method answers), and a same-named local does not shadow it (`size(2)` called the
method with `size` a parameter, printed 4).

## Measurement 2 — what actually silences the check

| candidate | result |
|---|---|
| declare the ivar `T?` (`nilable_ivars`) | compiles, but every read must then assert — `@lut[:x]` broke (see below) |
| `@x = uninitialized(T)` before the real assignment | compiles, type unchanged, no side effect |
| drop `self.` for the self-receiver call | compiles (and un-poisons the rest of the body) |
| `@x = (Hand.new(self)).as(Hand)`, temp + cast, helper function | all FAIL |
| nilable only in the OUTER class of the cycle (`@hand : Hand?`) | compiles (Crystal's own suggested fix), same read cost |
| `uninitialized` for `String \| Int32`, `Int64?`, `Array(Int64)`, a struct | all legal (probed) |
| only the parent's declaration nilable, subclass re-declares `SpValue` | `already declared as (SpValue \| Nil) ... trying to re-declare it in <sub> as SpValue` |

## Landed

1. **A** — `cr_subclass_init_skips_ivar(g, ci, name)`: an ivar is declared
   nilable when an emitted SUBCLASS in the chain defines its own `initialize`
   that does not assign it (a subclass with no `initialize` inherits the
   ancestor's and keeps the concrete type).
2. **B1** — `cr_self_call_bare(g, id, name)`: inside `initialize` a call whose
   receiver is `self` is emitted as a BARE call. Gated to a plain name (no
   setter, no operator) the enclosing class chain defines
   (`comp_method_in_chain`) and no local of the scope shadows.
3. **B2** — `cr_value_mentions_self_value(g, val)` + `cr_ivar_seed_type`: an
   ivar write in `initialize` whose value mentions `self` in a VALUE position
   (a call receiver does not count — B1 makes that value independent) is
   preceded by `@x = uninitialized(T)`, T spelled exactly as the declaration
   (the special `String | SpStr`, `Array(SpStr)` and boxed `SpValue` slots are
   reproduced; anything else is skipped).
4. The poly-ivar declaration branch ignored `inherited`, so a subclass
   re-declared `@v : SpValue` while the owner (now nilable) declared
   `SpValue?` — `test_bundle_classd_46` regressed on the first attempt. The
   branch now skips an inherited ivar like every other branch.

## Result

18-program manifest delta, all re-run through `scripts/crystal_corpus.sh`:
5 BUILDFAIL→**PASS** (`issue229_uncalled_cls_method`,
`inherited_factory_poly_param_narrow_attr`, `value_class_self_call_in_initialize`
from the cluster, plus `super_initialize_begin_else` and
`super_initialize_tail_rescue_mod` from the same A rule), 2 BUILDFAIL→**DIFF**
(second seams, rows owed at adoption), 11 unchanged. 0 PASS regressions.

The two DIFFs and their measured second seams:
- `array_push_stmt_ivar_set_by_name`: now builds; `instance_variable_set(:@reel,
  [100])` on an ARRAY-typed ivar emits an EMPTY `sp_ivar_set` case, because the
  arm loop has no spelling for an Array (`cr_unbox_fn` is NULL and it is not an
  object type), so the write is silently dropped (prints `[1, 5]` twice).
- `ivar_recv_before_boxed_index_user_brackets`: now builds; `@lut[:x]` boxes to
  `SpValue#[]`, whose `case @v` has no arm for a user class that defines `[]`
  (it raises `undefined method '[]'` where `sp_box_send` would answer 1).
