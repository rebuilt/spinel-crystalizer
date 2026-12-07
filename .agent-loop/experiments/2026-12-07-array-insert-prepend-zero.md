# 2026-12-07 (iteration 29) — `a.insert(0, v)` is Crystal's `insert(0, v)`

## Frontier (fresh census at HEAD `776cf8464`)

Re-ran the WHYS-keyed sole-obstacle census over all 9,159 programs
(`/tmp/opencode/i28/census.sh <list> <outdir> [jobs]`, env
`SPINEL_CRYSTAL_WHYS=1`, artefacts `/tmp/opencode/i28/s/all.tsv` +
`s/logs/*.log`): 6,260 refused, 2,310 with exactly ONE distinct obstacle.

    451  method 'X' is not in the Crystal subset   (proc 34, Complex 28, class 25,
                                                      method 20, ffi 19, define_method 10)
    224  method 'X' is not available on this receiver
         56  '<<' on immutable String (parked mutability model)
         15  frozen?  12 freeze  9 join  9 insert  8 localtime  7 to_sym
         7 respond_to?  6 Time.utc  6 strftime  5 trap  5 GC.stat  5 const_get
    221  exception class 'X' has no Crystal equivalent to catch (parked, soundness)

Nine sole-obstacle programs sit on the `Array#insert` refusal. The buckets above it
are parked with measurements (immutable-String `<<`, the boxed/union dispatches,
Thread#join's timeout behind Fiber, the exception catch-mapping wall), so `insert`
was this turn's item.

## Hypothesis

The refusal is BLANKET — `ty_is_array(rt) && name == "insert"` — so it also refuses
the one form where Crystal's own `insert` is exactly Ruby's: **index 0**. Ruby's
`a.insert(0, v)` PREPENDS for every array, empty included; Crystal's `insert(0, v)`
does the same. Index 0 also needs no knowledge of the receiver's length, which is
what makes it decidable for a receiver the emitter cannot size (a parameter, an
ivar, a call's answer) — unlike the padded (`i > size`) and negative
(`i < -size-1`) forms, which need the parked nil-extension model.

## Discriminating experiment

Two of the nine (`test/issue_2892.rb`, `test/issue_3165.rb`) are exactly
`def ins(arr, v) = arr.insert(0, v)` over a literal-built array, with their other
constructs already translated by n308 (`Array#bsearch`/`bsearch_index` with a
block). Hand-emitting them with the new arm and building:

    bin/spinel --target crystal test/issue_2892.rb -S > issue_2892.cr
    crystal build --release -o issue_2892.bin issue_2892.cr
    ./issue_2892.bin > got ; ruby test/issue_2892.rb > ref ; diff -u ref got

Both `issue_2892` and `issue_3165` are **byte-identical to live CRuby 4.0.9**. The
remaining seven need the padding (`array_insert_pads_nil`: `b.insert(5, 8)` →
`[1, 2, 3, nil, nil, 8]`), the negative rule, or a boxed element — untouched by
this rung and still refused by name.

## What landed

One shared predicate, `cr_insert0_shape()` (`src/codegen_crystal.c`, just above
`cr_missing_method`), consulted by BOTH the refusal gate and the emitter arm, so
the two can never disagree:

* no block, exactly two arguments, receiver present, no program method of the name;
* index node is `NK_IntegerNode` with value `0`;
* the argument is not a maybe-missing read (`cr_maybe_missing`);
* the receiver's element type is a concrete Crystal spelling
  (`cr_array_elem_type`) **equal** to the argument's own (`cr_map_type`) — the
  boxed carrier keeps its own `sp_box` arm, and a mismatched kind would be a
  build error rather than Ruby's widening.

The emitter arm (beside the two existing `insert` arms) then writes
`recv.insert(0, v)`. The refusal text is unchanged for every other index.

## Validation

* Manifest delta **exactly two rows** (`test_issue_2892`, `test_issue_3165`),
  2,899 → 2,901 emitted, 6,258 refused.
* The 121 programs that mention `.insert(` plus the gap-model canary, through the
  corpus harness: **2 transitions, both REFUSED→PASS**; 18 → 20 PASS, **0 PASS
  regressions**, 0 new DIFF, 0 BUILDFAIL moves.
* Full gate green: `agree=180 refuse=18 diverge=0`, inventory clean at 38 rows
  (0 fixable), manifest ok, `crystal_status.sh --check` green.

HEAD after this step: **2,732 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 129 /
REFUSED 6,258 expected** (measured run `20261207-023402` is at 2,727).

## What the item is NOT

`test/array_insert_pads_nil.rb` remains refused: the padded form needs the carrier
widened to `Array(T?)`, which is the nil-extension model. `cr_scan_gap_arrays`
already widens a single-write literal-backed local when a `[]=` store proves a
hole and every read is nil-tolerant (`cr_gap_read_ok`), so the unblock for the
padding rung is measured and small: teach the hole-proving walk to accept
`insert(i, v)` with `i > len` (and `i < -len-1`), teach `cr_gap_read_ok` to allow
an `insert` call receiver the way it allows `<<`/`push`, and emit the padding
through a gated helper. It stays one rung, not this one.
