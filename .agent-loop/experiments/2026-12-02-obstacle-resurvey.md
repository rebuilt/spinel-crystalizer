# 2026-12-02 — refusal frontier re-survey (after phase n192)

Whole-corpus obstacle survey at the iteration-6 HEAD, run with the repo's own
tool: `JOBS=16 scripts/crystal_obstacle_survey.sh` (9,159 programs, 6,550
refused, **2,283 sole-obstacle**). Full histograms are in the run's stdout; the
rows below are the ones the NEXT block needs.

## First obstacles (top)

    917  method 'X' is not in the Crystal subset
    709  an instance variable with a poly/unknown type
    578  keyword/rest parameters
    332  a yielding method in a program with a call on a poly (union) receiver ...
    247  a side-effecting statement in a class/module body
    199  a class named 'X' (a Crystal stdlib type ...)
    ...

## Sole obstacles (what one fix clears, top)

    482  method 'X' is not in the Crystal subset        <- long tail (proc 30, singles)
    203  the exception class 'X' has no Crystal equivalent to catch  (parked, 6 measurements)
    166  an instance variable with a poly/unknown type   (parked: boxed-ivar model)
     80  pattern matching
     80  a lambda/proc                                  (parked)
     65  an integer that overflows 64 bits
     62  method 'X' ... String is immutable and has no << (parked: mutable model)
     43  a side-effecting statement in a class/module body   <-- the coherent rung left
     42  keyword/rest parameters
     37  method 'X' is not available on this receiver (Object has no such method)
     37  a yielding method ... poly (union) receiver    (parked: union member list)
     36  a call on a class value ('X')                  (parked: class-value model)
     34  a multi-assign with a non-local target
     31  a keyword-argument hash in a positional position
    ...
     14  `class << obj`

The `class << obj` bucket is now 14 sole-obstacle programs (it was 18 before
phase n192 landed 4 of the module accessors; the other five of the nine need the
class-VALUE call).

## The 43-program class/module body-statement bucket

The emitter already emits a class-body statement in place (Pass 2,
`g->cb_cls`/`cb_node`), so a `puts`/local-write side effect is not the blocker:
43 programs are refused by the `risky` gate or by `cr_include_decl`. Their
first-refusal lines, joined to the source line the diagnostic names:

     11  include Comparable            <- the nilable/unknown `<=>` gate (this note's rung)
      3  include M                     (a user module reopened later)
     29  singles: `puts`, `ffi_lib`/`ffi_func`, `attr :title`, `class << self`,
         `def self.included(base)`, a nested `class C < B; prepend M; end`,
         `if defined?(::Rails)`, `begin`, `base.extend Comparable`, ...

### The 11 `include Comparable` refusals

`cr_include_decl` spells `include Comparable(T)` only when the class's `<=>` is
provably non-nil (`cmp->ret` not nil/unknown/poly and the tail mentions no nil
literal) — a `<=>` that can answer nil has no Crystal Comparable answer, because
Crystal's generic module requires an `Int32`-answering `<=>`, while Ruby's
`Comparable` raises `ArgumentError: comparison of X with Y failed` at each
operator. Every one of the 11 has a `<=>` with a nil arm
(`v.nil? ? nil : (cents <=> v)`).

The unblock to measure next: instead of `include Comparable(T)`, emit the
Comparable surface the class uses (`<`, `<=`, `>`, `>=`, `==`, `between?`,
`clamp`, `sort` comparator) from the class's own `<=>`, with Ruby's nil rule
(`sp_cmp_fail`-style `ArgumentError`), each method only when the program calls
it. First probe: hand-patch one program's emitted `.cr` with a nil-guarded
`<(other)` and confirm byte-identical output, then size the emission (which
methods, how many programs in the 11 use each).

Command to reproduce the bucket:

    JOBS=16 scripts/crystal_obstacle_survey.sh | grep -n "side-effecting"
    # or the per-program notes under /tmp/survey2/logs/<key>.log (SPINEL_CRYSTAL_WHYS=1)
