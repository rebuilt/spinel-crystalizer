# 2026-11-25 — the POLY/unknown instance-variable slot (iteration 62)

## Hypothesis

103 programs name `an instance variable with a poly/unknown type` as their sole
obstacle. The handoff framed the rung as "declare the slot as the boxed carrier",
but `CR_POLY_IVARS` is already `1` (src/codegen_crystal.c:1576) and the
declaration path already writes `@x : SpValue` for a `TY_POLY` ivar (line
~52006) with the write path boxing through `sp_box` (line ~49667) and a narrowed
read unboxing (line ~19311). So the refusals are not a missing carrier: they are
the *declines* — `cr_ivar_reads_safe` answering 0, or an analyzer type that is
not `TY_POLY` at all.

## Experiment 1 — why does each of the 103 decline?

A temporary `SPINEL_DBG_IVAR=1` print at the refusal site reported the ivar's
analyzer kind, whether `cr_is_poly` held, and — new — a reason code from inside
`cr_ivar_reads_safe`:

```
1 = the class exposes a generated/attr writer for the ivar
2 = THIS ivar's own read is a concrete receiver Crystal cannot resolve
3 = the read is the subject of a `case`
4 = the read is an argument of include?/index/rindex/member?
5 = SOME OTHER poly value (a local/parameter) is such a receiver
```

```sh
cat /tmp/exp/n61/ivar103.txt | xargs -P 22 -I{} bash -c \
  'SPINEL_DBG_IVAR=1 ./bin/spinel --target crystal {} -S >/dev/null 2>dbg/$(basename {} .rb).err'
cat dbg/*.err | grep DBGIVAR | sed 's/^DBGIVAR //' | awk '{print $2,$3,$4,$5}' | sort | uniq -c
```

Result (one refusal line per program; 103 programs):

| analyzer kind | n | poly | reason |
|---|---|---|---|
| `ty=50` TY_POLY | 21 | yes | 5 — an UNRELATED poly local |
| `ty=50` TY_POLY | 20 | yes | 2 — the ivar's own read |
| `ty=50` TY_POLY | 14 | yes | 1 — a generated attr WRITER |
| `ty=50` TY_POLY | 1 | yes | 3 — a `case` subject |
| `ty=22` TY_POLY_ARRAY | 25 | no | — (cr_map_type is deliberately non-concrete) |
| `ty=28` TY_SYM_POLY_HASH | 5 | no | — |
| `ty=23` TY_INT_ARRAY_ARRAY | 4 | no | — |
| `ty=49/29/12/51/45/36/30/17/13/10` | 14 | no | — CLASS, STR_POLY_HASH ×2, STR_RANGE ×2, FLOAT_ARRAY_ARRAY, METHOD, MUTEX, POLY_POLY_HASH, REGEX, TIME, RANGE |

Conclusion: the ceiling for the SCALAR carrier is 56, not 103, and the 47
container/other-kind programs are the parked **boxed-container model** (the same
one BLOCKERS names for `Hash#[]=` and the poly parameter), not this rung. That
confirms the handoff's expectation.

## Experiment 2 — which decline is a real gap rather than a real build error?

* reasons 2, 3, 5: the value is used where a concrete face is required. Those
  are genuine build errors (or, for 5, an *unrelated* gap the gate is only
  guessing at) — lifting them buys a BUILDFAIL in place of the honest refusal.
* **reason 1 is a fixable emitter gap**: the generated attr writer is emitted as
  `def x=(v)` … `@x = v` (src/codegen_crystal.c:53028), which stores the RAW
  argument into a slot declared `SpValue`. The normal ivar-write path already
  boxes; only the generated body bypasses it. Fixing the body removes the need
  for the gate clause: 14 programs, `rs1.txt`.

Measured over the 14 (`crystal_corpus.sh`): see the phase entry.

## Decision

Land reason 1 only: the generated writer boxes its value through `sp_box` and
answers the ARGUMENT (Ruby's attr writer answers the argument; Crystal's
assignment would answer the box), and the writer clause leaves
`cr_ivar_reads_safe`. Reasons 2/3/5 and the container bucket stay refused.

## Follow-up measurement (the next item)

The four REFUSED->BUILDFAIL programs all stop at the same build error:

    def initialize(@a : untyped, @b : untyped)
                          ^
    Error: unexpected token: "untyped"

Sizing it: every one of the 9,159 programs was emitted to
`/tmp/exp/n62/allsrts` (JOBS=22) and `grep -lw untyped *.cr` answers EXACTLY
those four files, so the defect is not a family -- it is four programs, all of
them this rung's own exposures. The mechanism is two appends, not a missing
feature: `cr_map_type` (src/codegen_crystal.c:2056) APPENDS the literal
`untyped` to its buffer and returns 0 for an unknown kind, and
`cr_struct_elem_types` (:32253) handles that 0 by APPENDING `SpValue` to the
same buffer -- hence `include Enumerable(untypedSpValue)` and
`def each : Enumerator(untypedSpValue)` in the emitted text. The constructor
parameter list near :52270 is the second site: `all_ivars_typed` now admits a
POLY member because the declaration spells `SpValue`, and the parameter still
spells `cr_map_type`'s text. Cheapest discriminator for the next turn: hand-patch
one emitted file (`untyped` -> `SpValue` in the parameter, `sp_box` at the
assignment, `sp_unbox_as` at any concrete-face read) and build it -- that says
whether the four are one rung or a member value model.
