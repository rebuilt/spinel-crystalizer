# 2026-10-28 — the poly/unknown-ivar family has no read-safety-table unblock

## Hypothesis (BLOCKERS #27)

The obstacle survey's largest non-exception sole-obstacle bucket is
`an instance variable with a poly/unknown type` (117 programs). BLOCKERS #27
recorded the unblock as a **per-operator read-safety table**: `cr_ivar_reads_safe`
blanket-accepts every binary operator as a boxed-operand position today, so the
theory was that a narrower table (which operators accept an `SpValue`) would let
more poly ivars be declared `SpValue` without the downstream build failures.

## Step 1 — which predicate actually refuses

Instrumented `cr_ivar_reads_safe` with env-gated `fprintf` on each of its three
refusal paths, plus the declaration site, and classified the corpus:

```sh
SPINEL_CRYSTAL_IVAR_DEBUG=1 bin/spinel --target crystal <prog> -S
```

- 70 programs have exactly one distinct refusal line (the "poly/unknown type"
  one); the survey's 117 also counts programs where the same reason repeats.
- Of those 70, **40 are blocked only by scalar-poly ivars** (`ty=50`, `poly=1`)
  and **30 by poly containers** (`ty=22/23/29`, `poly=0`) — the latter need an
  `Array(SpValue)` / `Hash(SpValue, SpValue)` *declaration* (the
  mixed-literal/container pin), which this predicate cannot reach at all.
- Refusal reasons inside the 40 scalar-poly ones: an `attr_writer`/`def x=`
  writer **11**, receiver call `[]=` **7**, `<<` **2**, `value`/`run`/`fetch`
  **2 each**, `size`/`to_ary`/… **1 each**. No binary operator appeared at all,
  so the per-operator table BLOCKERS #27 proposed is not what blocks them.

## Step 2 — per-name measurement on the 40

A temporary hook (`SPINEL_CRYSTAL_IVAR_SAFE=<csv>`) treated the listed names as
safe, and each configuration ran the 40-program list through
`scripts/crystal_corpus.sh`:

| allowance | PASS | DIFF | BUILDFAIL | REFUSED |
|---|---|---|---|---|
| `<<` only | 0 | 0 | 1 | 39 |
| `[]=,value,run,fetch,<<,size,to_ary` (every observed name) | **1** | **1** | **12** | 26 |

The program-level predicate fails if *any* poly read is unsafe, so a single name
unlocks almost nothing, and the full set is still net-negative.

## Step 3 — the ceiling

`SPINEL_CRYSTAL_IVAR_FORCE=1` made `cr_ivar_reads_safe` always answer 1 (every
poly ivar declared `SpValue`, writers and `[]=` included):

```sh
SPINEL_CRYSTAL_IVAR_FORCE=1 bash scripts/crystal_corpus.sh \
    /tmp/exp/ivar/polyonly.txt /tmp/exp/ivar/run-force 12
```

| verdict | count | programs |
|---|---|---|
| PASS | **5** | `issue_266_def_length_inference`, `issue_3136`, `issue_3207`, `nil_default_param_unsupplied`, `poly_recv_fetch_arm_incompat` |
| DIFF | **5** | `case_when_value_constant`, `numeric_method_displaced_by_user`, `poly_array_pop_under_user_name`, `poly_hash_fetch_dispatch`, `user_pack_join_block_param` |
| BUILDFAIL | **30** | (below) |

So even an oracle-perfect read-safety predicate is worth **+5 PASS / +5 silent
DIFF / +30 new M3 rows** on this family. It cannot be landed.

The 30 build failures are a 14-way long tail, which is why no single seam can
recover them: `SpValue#[]=` arity (2), `unexpected token: "untyped"` (2),
`undefined method 'size' for SpValue` (2), `sp_box(M::WorkerA)` (2), and
one each of `sum`, `round`, `zero`, `<<`, `[]?` on `SpValue`, a nilable
`@k` in a subclass, `Int64` used as a class, `gsub` on an `Int64 | String`
union, `name` on `(Pen.class | Shelf.class | Nil)`, and a stray `||`.

## Conclusion — reverted

The per-operator table is **not** the unblock. The family is a representation
long tail: a boxed ivar's value needs the *method surface* on `SpValue`
(`size`, `<<`, `sum`, `round`, `zero`, `[]?`, `[]=` arities) and the poly
container declarations (`Array(SpValue)` / `Hash(SpValue, SpValue)` for the 30
`ty=22/23/29` programs) before a scalar read-safety predicate can pay. Reverted
(`git checkout src/codegen_crystal.c`), `bin/spinel` rebuilt from the committed
sources; no source change and no counts move: PASS 994, DIFF 71, BUILDFAIL 305,
REFUSED 6,563 expected against the adopted 969 baseline.

The measurement also bounds the next two items: the container-ivar declaration
rung has 30 measured programs behind it, and the `SpValue` method surface is
each worth 1–2 programs.
