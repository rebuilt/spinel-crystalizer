# 2026-11-25 — the Struct `[]=` writers' frozen check sits in the class body (iteration 68)

Item: `## NEXT` — `buf_puts(b, "    SpFrz.check(self)\n")` is emitted BEFORE each
`def []=(...)` signature of a synthesized Struct, so the call lands in the CLASS
BODY (where `self` is the class, not an instance), runs once at class definition,
and the setter body checks nothing.

## Census (run `20261125-054408`, 2,408 emitted programs)

An awk pass over `work/*.cr` for a line `    SpFrz.check(self)` immediately
followed by a `  def []=(` line finds **exactly 5 programs** —
`test_issue_3078`, `test_issue_3119`, `test_object_freeze_flag`,
`test_poly_ivar_set_frozen`, `test_respond_to_send` — **all baselined PASS**. So
the step is booked as 0 PASS unless a program of that shape also writes a member
through a computed key after a `freeze` (none does).

## Why the five are PASS anyway — the emitter rewrites the literal-key form

`/tmp/exp/inc68/probe.rb` (a frozen Struct, every key shape) is emitted
**byte-identical to CRuby today**. The reason: `s[:a] = 9`, `s["b"] = 9` and
`s[0] = 9` with a LITERAL key are rewritten to the attr writer —

    try("sym valid") do
      (s.a=(9_i64)
    9_i64)

— and the attr writer carries its check INSIDE the body (`def a=(v)\n
SpFrz.check(self)\n @a = v\n end`, :53082). The mis-placed check only matters for a
key the rewrite cannot see.

`/tmp/exp/inc68/probe2.rb` uses a computed key, which reaches the real `[]=`:

    k = :a;   s[k] = 9
    ks = "b"; s[ks] = 9
    n = 0;    s[n] = 9

and the divergence is observable:

| line | CRuby 4.0.9 | emitted today |
|---|---|---|
| `s[k] = 9` | `FrozenError: can't modify frozen S: #<struct S a=1, b=2>` | `no error` |
| `s[ks] = 9` | `FrozenError: …` | `no error` |
| `s[n] = 9` | `FrozenError: …` | `no error` |
| `p [s.a, s.b]` | `[1, 2]` | `[9, 9]` |

So this is a WRONG ANSWER (a silent write through a frozen receiver), not a build
error — the class-body call is a harmless no-op against the class object.

## Where the check goes — decided by the probe, not by prose

CRuby's `Struct#[]=` resolves the member/index FIRST and tests the frozen bit when
it writes. Probed on `S = Struct.new(:a, :b); s.freeze`:

| shape | CRuby |
|---|---|
| `s[:a] = 9` / `s["b"] = 9` / `s[0] = 9` / `s[-1] = 9` | `FrozenError: can't modify frozen S: #<struct S a=1, b=2>` |
| `s[:zz] = 9` / `s["zz"] = 9` | `NameError: no member 'zz' in struct` |
| `s[9] = 9` | `IndexError: offset 9 too large for struct(size:2)` |
| `s[-9] = 9` | `IndexError: offset -9 too small for struct(size:2)` |

A MISS therefore beats the frozen check, so one statement above the `case` is wrong
for the Symbol/String overloads: it would raise `FrozenError` where CRuby raises
`NameError`. The value is already evaluated by the caller, so nothing else moves.

Two spellings, matching each overload's own resolution order:

- **Symbol / String**: wrap each member arm —
  `when :a then (SpFrz.check(self); @a = value)`. A miss still falls to the
  `else raise NameError`, and the parenthesised sequence answers the assignment, so
  the setter still answers the stored value.
- **Int64**: one statement `SpFrz.check(self)` AFTER the two bounds raises, before
  `case i` — every index that gets past them reaches an assignment arm.

Hand-patching `probe2.cr` exactly that way builds and is **byte-identical to CRuby**
(`diff -u ref2.out got2p.out` empty).

Trap found while hand-patching: the `[]` READER emits the same two bounds-raise
lines as `[]=` (the difference is only the `case i` arms: `@a` vs `@a = value`), so
a search-and-replace that keys on the bounds text puts the check in the reader.
The emitter writes the two forms from different code, so it is not exposed there,
but any later edit that factors them must keep the check out of the reader.

## Scope notes

- `ci->is_data` keeps its exclusion: Ruby's `Data` has no `[]=` at all (its own
  arm answers NoMethodError).
- The boxed group (n96's widened member) wraps the boxed store the same way:
  `when :b then (SpFrz.check(self); @b = sp_box(value))`.
- The `sp_ivar_set` check (:52154) and the attr-writer checks (:53088/:53093) are
  already inside their bodies, and `instance_variable_set` takes no name to
  resolve, so checking first agrees with Ruby there.

## After the change (measured)

`probes 1–3` re-emitted from the rebuilt compiler are byte-identical to CRuby
(`probe3.rb` covers the boxed group: `s[k] = 5` on a frozen struct whose member is
`SpValue` raises `FrozenError`, `s[:zz] = 8` still raises `NameError`).

Manifest: 5 changed rows, exactly the census programs; 2,409 emitted / 6,750 refused
(unchanged). The affected family — every emitted program with a `def []=(key : Symbol`
or an `SpFrz.check(self)` line, 95 programs, last run 84 PASS / 11 BUILDFAIL — through
the corpus harness: 85 PASS / 1 DIFF / 9 BUILDFAIL. The two status moves are n96's,
already recorded (`test_issue_3112` BUILDFAIL→PASS, `test_struct_block_anonymous_name`
BUILDFAIL→DIFF); neither program re-hashes under this change, so the emission delta
proves this phase moves no corpus verdict. The honest booking is 0 PASS, 0 regressions.
