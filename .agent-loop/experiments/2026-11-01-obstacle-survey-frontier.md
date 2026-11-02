# Frontier rebuild: the obstacle survey, and the class-body `alias` slice

Date: 2026-11-01 (iteration 469). The BUILDFAIL survey's remaining clusters are
all parked (poly-hash stores, poly dispatch, `Thread#[]`, the Hash-miss nil
boundary, `Pointer#copy_from`), so the queue was rebuilt from
`scripts/crystal_obstacle_survey.sh` (the refusal frontier, where `only` is the
real upper bound).

## The refusal frontier (measured)

9,159 programs, 7,347 refused, 2,420 sole-obstacle. Largest `only` buckets:

```
  535  method 'X' is not in the Crystal subset
  173  the exception class 'X' has no Crystal equivalent
  158  a side-effecting statement in a class/module body
  143  an instance variable with a poly/unknown type
  102  String mutators on an immutable String (`<<`)
   81  a lambda/proc
   70  pattern matching (`case ... in ...`)
   59  Crystal's Object has no such method
   57  an integer that overflows 64 bits
```

The 535 bucket is heterogeneous; aggregating the actual method names over all
7,347 refused programs (`SPINEL_CRYSTAL_WHYS=1`) gives

```
  340 proc        275 block_given?   166 method     141 class      129 Rational
   58 b            57 Complex         55 instance_exec  40 lambda  36 encoding
   34 instance_eval 31 read           30 hash        28 upcase!   26 lazy
   24 setbyte      24 instance_variable_set  23 slice!  23 instance_variable_get
```

Every head of that list is a PARKED representation rung (Proc/lambda, class
objects / `Object#method`, Rational/Complex), so no cheap name rung exists.

## The `alias` slice (measured, rejected)

`a side-effecting statement in a class/module body` is a deliberate ORDERING
refusal (class bodies are emitted in Pass 1, before top-level code, so their
statements would run out of order). A narrow slice looked safe: an `alias`
statement is a pure declaration the analyzer has already resolved (#3737), so
skipping it should clear the bucket's alias programs. Measured: 9 programs move,
and ALL of them degrade — 8 REFUSED→BUILDFAIL and 1 REFUSED→DIFF — because the
alias statement was hiding a later seam. Reverted.

## Conclusion

No source change, no PASS move; tree back at HEAD (build + manifest check green).
The next rung with real upside is one of the parked representation ones; of
those, `String mutators on an immutable String` (102 sole-obstacle) is the only
one whose model (SpStr) already exists for the mutation, and the class-body
ordering rung (158) needs the class body split into a hoisted declaration plus a
statement run at its source position — a structural change to measure on a
single program (a body with `puts` before/after it) before any implementation.
