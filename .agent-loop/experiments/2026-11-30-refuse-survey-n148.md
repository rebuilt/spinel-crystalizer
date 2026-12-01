# Fresh first-obstacle survey at the n148 HEAD (2026-11-30)

`JOBS=12 bash scripts/crystal_refuse_survey.sh` over all 9,159 programs
(spinel-only emission, first refusal line per REFUSED program). Counts are
FIRST-obstacle, so they overstate each bucket's PASS potential; the sole-obstacle
ranking from the n147 census is the one that sized the Hash.new(default) rung.

```
 930 method 'X' is not in the Crystal subset            (parked value models dominate)
 743 an instance variable with a poly/unknown type      (parked)
 563 keyword/rest parameters                            (measured: 2 PASS / 11 exposures)
 328 yielding method over a poly (union) receiver       (parked: emitted-union member list)
 287 a side-effecting statement in a class/module body
 197 class named 'X' (stdlib generic collision)         (Sp_ rename model, partly landed)
 154 + 124 exception class 'X' has no Crystal equivalent (parked: per-name ancestry)
 138 a lambda/proc                                      (parked Proc value model)
 125 method 'X' not available on this receiver (Object)  (spelling gaps -- needs triage)
 121 an integer that overflows 64 bits                   (parked promote)
 108 a keyword-argument hash in a positional position
 100 pattern matching
  94 a `super` in a class whose superclass has no superclass
  89 String#<< on the immutable String                   (parked mutable identity)
  72 a String parameter handed both a mutable String and a non-String
  64 Thread.new / 42 Fiber.new                          (parked)
  64/50/45 block parameter (&b / &blk / &block)          (parked n139/n140 shapes)
  60 multi-assign with a non-local target                (parked analyzer lowering)
  52 a call on a class value                             (parked class-value model)
  48 an instance variable in a class method              (Crystal has no metaclass storage)
  44 InstanceVariableOrWriteNode                         (parked reader-aware model)
```

Candidates the next turn should size before picking, cheapest first:
`String#center` (2 sole obstacles, a pure spelling rung with a gated helper),
the 125-program "Object has no such method" bucket (triage the names -- the
census shows which spelling is missing), and the 48-program class-method ivar
storage rung (a per-class storage model, larger).
