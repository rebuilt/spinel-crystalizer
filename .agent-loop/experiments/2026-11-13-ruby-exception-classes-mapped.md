# The emitter's own exception classes: Ruby names, raise side only (iteration 964)

Item (driver, iteration 13): `cr_exception_name` refuses NoMethodError, TypeError,
NameError and RangeError although the emitter DECLARES some of them for its own
raise sites, so a program that merely NAMES one is refused.

The driver's plan was to map the class in every position (rescue included). This
turn measured that first, and it is a dead end — the same conclusion iteration
936 reached for a slightly different prototype, now re-measured at HEAD with the
540 iterations of raise-side work that landed since.

## Sole-obstacle set

The 201 corpus programs (of the 1,654 whose source mentions one of the names)
whose ONLY `SPINEL_CRYSTAL_WHYS=1` refusal reason was
`the exception class '<X>' has no Crystal equivalent`:

```sh
cd /tmp/exp/iter12/exlogs    # the previous iteration's per-program why-logs
for f in *.log; do u=$(grep '^spinel-crystal-why:' $f | sort -u)
  n=$(printf '%s\n' "$u" | grep -vc 'exception class')
  [ "$n" = 0 ] && printf '%s\n' "$u" | grep -q 'exception class' && echo $f; done > /tmp/exp/iter13/sole.txt
# 201  (NoMethodError 166 lines, TypeError 108, NameError 59, RangeError 15, ...)
```

## A. Map the name everywhere (rescue included): REJECTED

`cr_exception_name` was taught the four names (mapped to the declared class),
`class NoMethodError < NameError` was spelled with Ruby's ancestry, and every
`SpNamedError.new("X", m)` site kept its own class. The 201 programs then ran:

```
PASS 17   DIFF 42   BUILDFAIL 117   REFUSED 24   HANG 1     (201 programs)
```

17 gains against 42 REFUSED→DIFF. The DIFFs are programs whose protected body
does not raise Ruby's class at all: `@rows.each` on a nilable ivar asserts
(`NilAssertionError`; Ruby raises NoMethodError), a store raises `TypeCastError`
where Ruby raises `TypeError`, and so on — the emitters' raise sites are only
Ruby-faithful where a helper was written for them. A clause that maps to the
class then silently misses. That is the same measurement iteration 936 recorded
(5 PASS / 37 DIFF over 199 programs) and the same conclusion: the rescue side
cannot be claimed before each builtin raise site is faithful.

## B. Raise side only: LANDED

A rescue clause naming one of the four still refuses (with the old text, so
`scripts/crystal_reject_test.sh` keeps its case), while every other position
maps: `raise TypeError, "x"`, `TypeError.new("x")`, `class MyErr < NameError`,
`.class` on such an object, and a user subclass of one. That slice is exact,
because the object the program sees is the class the emitter constructed.

```
PASS 5   DIFF 3   REFUSED 193                              (201 programs)
```

The three DIFFs were latent divergences that the refusal had been hiding, not
consequences of the mapping:

1. `e.class == ArgumentError` and `e.class == MyErr` answered **false**.
   `e.class` is the `SpClassName` shim (`@name`), while a bare constant is a
   Crystal metaclass; `Object#==` is identity there, so equal names compared
   unequal. Probe: `begin; raise ArgumentError, "x"; rescue => e; p e.class ==
   ArgumentError; end` printed `false` at HEAD (a plain latent divergence).
   Fixed by `SpClassName#==(other : Class)` comparing
   `sp_meta_ruby_name(other.to_s)` (de-mangled, `Sp_` un-renamed,
   DivisionByZeroError/SpMain/SpRbObject taken back to Ruby's names).
2. `$!.class` outside any rescue: `$!` is read as `SpErr.last.not_nil!` and
   crashed; Ruby answers NilClass. Fixed by emitting the `.class` receiver
   nil-tolerantly for a `$!` read (`sp_ruby_class_name(Nil)` is already
   `NilClass`).
3. `begin; raise ArgumentError, "a"; ensure; raise TypeError, "b"; end`: Ruby
   gives the second exception a CAUSE of the first ($! during an ensure), and
   the backend's `SpCause` slot was only set by rescue clauses. A begin with an
   ensure and no rescue/else clause now parks its body's exception in the slot
   (`begin B rescue __ce; SpCause.last = __ce; raise __ce end`), restoring the
   previous value in an ensure around the ensure body so an ensure that RAISES
   leaves no stale value for a later unrelated raise.

```
PASS 8   DIFF 0   REFUSED 193                              (201 programs)
```
(the eight: `exception_cause_ensure_reraise`,
`exception_class_array_inspect`, `if_isa_fold_oint_arm`,
`reraise_nested_rescue`, `superclass_missing_body_skipped`,
`superclass_missing_in_module`, `superclass_missing_qualified_path`,
`exception_real_objects`)

## What is NOT claimed

- `rescue NoMethodError` / `TypeError` / `NameError` / `RangeError` stays a
  named refusal. The 42-program measurement above is the reason, and the
  refusal text now says so instead of "no Crystal equivalent".
- The name table is the four classes the emitter declares. `SystemCallError`,
  `FloatDomainError`, `IOError`, `LocalJumpError`, `SystemStackError`,
  `SocketError`, `UncaughtThrowError`, `LoadError` and `SystemExit` stay
  refused: each needs its own runtime class and its raise sites audited.
