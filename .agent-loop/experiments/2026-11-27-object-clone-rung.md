# 2026-11-27 — the `clone` rung (n142)

## Item

`.agent-loop/STOP` absent. HEAD `8a2d928be` (n141, Rational), claim
`pass=2330 diff=34 exitdiff=2 buildfail=89 refused=6704`. `## NEXT` names
Ruby's `Object#clone` (+ its `dup` gaps) as the item: five corpus programs
refuse with `clone` as their ONLY obstacle (census in
`experiments/2026-11-27-rational-rung-rational-c-port.md`):

| program | `clone` sites |
|---|---|
| `test_dup_in_proc_declares_pool` | 1 |
| `test_dup_drops_singleton_methods` | 1 |
| `test_hash_default_through_derived_hashes` | 1 |
| `test_nil_object_dup_clone` | 10 |
| `test_object_dup_initialize_copy` | 1 |

## What CRuby answers (probe `~/.cache/spinel-n143/exp/p1.rb`, `p2.rb`)

Ruby here is 4.0.9 (`/run/current-system/sw/bin/ruby`).

- `clone` on an immediate answers **the receiver itself** — `nil.clone.equal?(nil)`,
  and the same for `true`, `false`, an Integer, a Float, a Symbol.
- `clone(freeze: false)` on any of those raises
  `ArgumentError: can't unfreeze NilClass|TrueClass|FalseClass|Integer|Float|Symbol`.
  `freeze: true` freezes the copy; `freeze: nil` and the no-key form copy the bit.
- A frozen object's `clone` is frozen, `dup`'s is not; `freeze` makes
  `frozen?` true.
- `dup`/`clone` both call the object's own `initialize_copy`, which runs **after**
  the copy is made, on the copy, with the original as argument.
- `[1,2].clone(3)` → `ArgumentError: wrong number of arguments (given 1, expected 0)`;
  `.clone(take: false)` → `ArgumentError: unknown keyword: :take`;
  `.clone(freeze: "x")` → `ArgumentError: unexpected value for freeze: String`.
- **Ruby 4.0.9 keeps the default proc through `dup`** (`h2.default_proc[h2,:z]`
  → `:z`). Iteration 89's inventory note ("CRuby drops the default_proc on dup")
  is stale for this oracle; the emitted `dup`'s `{}` is the correct answer for a
  non-empty hash, so no DIFF moves either way.

## What Crystal 1.19.1 gives (`q1.cr` … `q5.cr`)

- `Nil#dup` **exists** and answers `nil`; `x.dup` inside `try { |v| v.dup }`
  type-checks for `K?` **and** `K` and keeps the non-nil `K` (so the `try` form
  needs no `is_a?(Nil)` arm).
- `clone` is **not** defined on a union (`(K | Nil)#clone` is a build error), so a
  `clone` on a possibly-nil receiver must go through `try`/`nil?`.
- `x.dup` on a user class copies the ivars and does **not** run a user-written
  `initialize_copy`; that hook must be called by the emitter.
- `def initialize_copy(o : Base)` declared in a parent is emitted with its
  annotation, so a subclass call site `c.initialize_copy(v)` where `v` is the
  subclass compiles.

## The five programs, measured

- `test_dup_in_proc_declares_pool` — **already PASSes once `clone` is a plain
  `dup`**: substituting `clone`→`dup` and building emits `7`, CRuby's answer
  (the block parameter `o` is a single-write local, so Crystal monomorphizes it
  to `Item` and `o.dup()` is fine — the `.try` form is unnecessary and a plain
  call is what the shape wants).
- `test_object_dup_initialize_copy` — needs **`initialize_copy`**: with
  `clone`→`dup` the program builds but answers `[[1, 2], [1, 2]]` / `false` /
  `[1, 2]` where CRuby answers `[[1], [1, 2]]` / `true` / `[1]` (four of the
  six lines are wrong without the hook).
- `test_nil_object_dup_clone` — needs the immediate answers above plus a
  nilable-receiver `dup`: the emitter today prints
  `sp_nil_recv(<recv>, "dup")`, i.e. `undefined method 'dup' for nil`, where
  Ruby answers `nil`.
- `test_dup_drops_singleton_methods` — needs `clone` to **copy a singleton
  class** (`def o.extra`; `o.singleton_class.ancestors`): out of scope (the
  parked singleton/class-value model), so it keeps a named refusal.
- `test_hash_default_through_derived_hashes` — the default-proc piece is
  corpus-dead for this program: with `clone`→`dup` the next error is
  `Hash(Int64, String)#[]= value must be String, not Array(Int64)` for
  `m = Hash.new { |hh,k| hh[k] = [k] }` beside `m[1] = "one"` and `m["s"] = 2`
  (the parked boxed-container model), and its last line
  `g.merge({})["a"]` hits `undefined method 'merge_empty'`. Refuses either way.

## Design (four pieces, one emission seam)

A new `clone` arm in `cr_emit_call_special`, which runs **before** the builtin
allowlist, so a shape the arm cannot model returns 0 and keeps today's named
refusal (`method 'clone' is not in the Crystal subset`):

1. **Immediate kinds** (nil/Bool/Integer/Float/Symbol, by the analyzer's receiver
   type, and any receiver whose emitted form is known-immutable) answer the
   receiver itself; `fzl` is honoured so a frozen literal freezes a
   `freeze: true`/absent clone.
2. **`freeze:` keyword** — `false` raises `ArgumentError: can't unfreeze <Class>`
   for the immediate kinds (and, at a call site, refuses whenever the receiver
   could be nil, because Ruby evaluates the receiver first); `true` freezes
   through `SpFrz` (its existing gate); any other argument is refused by name.
3. **A nilable receiver** for `dup`/`clone` is no longer routed through
   `sp_nil_recv`/`.not_nil!` — Ruby calls the method — and keeps its nil through
   `cr_call_may_nil`, so the OUTER receiver position still asserts with the
   OUTER method name.
4. **`dup`/`clone` with an argument, and `clone` on a receiver whose class has a
   singleton** (`def o.m`), are refused by name.

## Result

**Landed (phase n142): 4 REFUSED→PASS, 0 PASS regressions, 0 new DIFF, 0
exposures.** The manifest delta is exactly 8 programs — the 4 newly emitted
(`test_nil_object_dup_clone`, `test_object_dup_initialize_copy`,
`test_dup_in_proc_declares_pool`, `test_issue_3021`, all REFUSED→**PASS**, each
byte-identical to CRuby 4.0.9 on stdout, stderr and exit status) plus the 4
baselined PASSes whose emission changes and which re-ran and held
(`test_data_dup_clone_frozen`, `test_respond_to_send`, `test_issue_2946`,
`test_hash_store_via_local_from_param_element` — that last one keeps its
BUILDFAIL on an unrelated `[]=` seam). 2,455 → 2,459 emitted / 6,704 → 6,700
refused of 9,159. Gate green (`agree=141 refuse=16 diverge=0`).

What actually shipped differs from the sketch above in three places, each
decided by a probe rather than by prose:

1. **No immediate arms.** Crystal's own `dup`/`clone` answer Integer, Float,
   Symbol and Bool with the receiver, exactly as Ruby does, so the emitter
   claims only `TY_NIL`, a user object, `TY_POLY` and `TY_UNKNOWN` and lets
   every other receiver keep its named refusal. That is also why
   `Hash#clone` (piece (b)) is NOT landed — `test_hash_default_through_derived_hashes`
   stays refused, and correctly so: it next needs the parked boxed-container
   model (`Hash(Int64, String)#[]=` value) and `merge_empty`.
2. **Three top-level gated helpers, not per-class methods** — `sp_dup_ic`,
   `sp_clone_ic` (carries the frozen bit), `sp_clone_frz`, `sp_clone_unfreeze` —
   each doing `c = v.dup; c.initialize_copy(v) if c.responds_to?(:initialize_copy)`.
   The `responds_to?` guard is what lets ONE helper type-check for a Crystal
   union, which no per-class method could do. `sp_dup_ic` is emitted only when a
   class actually defines `initialize_copy`, so the ordinary `dup` stays Crystal's
   own and no other program's prelude grows.
3. **A nilable receiver answers nil, but not for `freeze: false`.** Ruby tests
   the impossible request before asking the class, so `nil.clone(freeze: false)`
   is `ArgumentError: can't unfreeze NilClass` (measured) while `nil.clone` is
   `nil`. The emitter wraps a nilable receiver as
   `(__spd = recv; __spd.nil? ? nil : helper(__spd))` — needed because Crystal
   has no `clone` at all on a union that holds a user class — and a literal-nil
   receiver with `freeze: false` emits the raise inline, which keeps the helper
   from being instantiated at `Nil`.

Two pieces of the NEXT item were deliberately NOT forced: `dup`/`clone` on a
receiver with an object singleton (`def o.m`) refuses by name — Ruby's `clone`
copies the singleton class and the emitted object does not carry one, so
`test_dup_drops_singleton_methods` keeps the honest refusal; and `Hash#clone`,
whose default-proc copy Ruby keeps and `dup` drops, stays refused with its
receiver (only a literal `true`/`false` `freeze:` flag is accepted —
`cr_clone_freeze_kw` reads both the `KeywordHashNode` in the argument list and
the analyzer's own `keywords` list, and refuses a second or computed flag).

Bookkeeping note for the next turn: the `SpFrz` identity registry is emitted in
the runtime PRELUDE, before Pass 1/2, so the frozen facts a `clone` needs are
collected by a new pre-pass `cr_scan_object_clone` (it sets `uses_init_copy`,
`uses_clone` and `uses_frz_registry`). `uses_frz_registry` deliberately does NOT
set `uses_frozen_model`: that flag turns on the per-write frozen checks, and a
program that only clones must not gain them. `clone_unfreeze` is set at emission
time, since a `freeze: false` is only known once its call is emitted.
