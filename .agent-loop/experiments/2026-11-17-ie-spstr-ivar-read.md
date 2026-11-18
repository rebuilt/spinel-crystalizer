# Item E slice 3f — an `instance_eval`/`instance_exec` block reading a mutable-String ivar

Date: 2026-11-17 (driver iteration 28)

## Question

Iteration 27 measured `test/instance_exec_fresh_receiver_gc` refusing only on
`cr_ie_ivars_ok`'s `cr_ivar_is_spstr` arm (the reduced program
`K.new(u1).instance_exec { ...; [x, @name] }` printed `ivars=0`). Can the arm
accept a `String | SpStr` slot, and what else does the program need?

## H1: the read can keep the handle and answer exactly the declared type

The class's generated `sp_ivar_get` boxes the slot with `sp_box(@name)`;
`SpValue::Raw` already includes `SpStr`, so the box carries the SpStr HANDLE
itself. `.raw.as(String | SpStr)` (or `.as?` when the declaration carries the
nil arm) therefore reproduces the declared type, and a plain (non-block) read
of the same ivar emits the bare `@name`, whose declared type that is.

Probe (`/tmp/exp/ie-spstr-ivar/p1.rb`, `p3.rb`, `p4.rb`):

- `p [1, k.name]` on a reader over the slot emits `p([1_i64, k.name()])` and
  prints `[1, "uu"]` byte-identically to CRuby, so an `Int64 | String | SpStr`
  array literal renders with the handle in place.
- `@name.upcase` / `@name << "x"` inside the class emit `@name.upcase()` /
  `sp_mut_shovel(@name, "x")`, i.e. the union is directly usable.

## H2: the target's next seam is `sum` on a Range, and it is one arm

With the ivar arm in place the target emits; the build is clean and the run
matches CRuby until `p((1..4).instance_exec(**h) { |k: 1| [k, sum] })`:

```
Unhandled exception: undefined method 'sum' for an instance of Range(Int64, Int64)
  from 't.cr' in 'sp_sum_any'
```

`sp_sum_any` (the poly/union `sum` dispatch) had only Array arms, so a Range
receiver fell to the catch-all NoMethodError. Ruby's integer `Range#sum` is the
closed form (an exclusive end shifts the last term by one); the emitted arm is
`(a+b)*n//2` / `(a+b-1)*n//2` with `n <= 0` answering 0, so a long range costs
no memory (Crystal's `Range` has no `sum` at all). Probed against CRuby:
`(1..4)`=10, `(2..5)`=14, `(1...3)`=6, `(4..1)`=0. A Float range is left to the
catch-all: CRuby itself raises `TypeError: can't iterate from Float`, so there is
no Ruby answer to reproduce.

## Result

- `test_instance_exec_fresh_receiver_gc` REFUSED→**PASS**, byte-identical to
  CRuby (`diff` clean).
- Family subset (the 146 programs naming `instance_eval`/`instance_exec` plus
  the 13 changed `sp_sum_any` users, 159 programs) before/after:
  **24 PASS / 135 REFUSED → 25 PASS / 134 REFUSED**, no other transition, no
  BUILDFAIL, no DIFF.
- Manifest delta exactly those 14 rows (13 `sp_sum_any` helper users + the
  target, which is NEW-EMIT).
- The `cr_ivar_decl_nilable` extraction is emission-neutral: every other
  program's hash is unchanged.
