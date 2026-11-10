# `chunk_while`/`slice_when` on a poly receiver, and the nil union member

Date 2026-11-10 (iteration 878). Frontier: the BUILDFAIL survey singleton
`undefined method 'chunk_while' for Nil` (`test/safe_nav_chunk_family`).

## Hypothesis

`def runs(v) = v.chunk_while { … }.to_a` is unannotated, so Crystal instantiates
the body per call site. `runs(pick(1))` passes `Array(Int64) | Nil` (pick's tail
is `cond ? [...] : nil`), and the Nil member has no `chunk_while`:

    Error: undefined method 'chunk_while' for Nil (compile-time type is (Array(Int64) | Nil))

CRuby raises NoMethodError for the nil receiver, so the emitted body can bind the
receiver once, raise Ruby's message for nil, and call the method on the narrowed
value (Crystal narrows after a nil check with a raise).

## Probes

1. `(begin; t = recv; raise NoMethodError.new("undefined method 'chunk_while'
   for nil") if t.nil?; t; end).chunk_while { … }` compiles for both the Array
   and the Nil instantiation and matches CRuby on a non-nil receiver.
2. The FIRST version fired on the safe-navigation sites too (`v&.chunk_while`),
   which the emitter lowers to `.try { |x| … }`; the arm swallowed the call and
   dropped the nil guard, so the program raised where Ruby answered nil. The arm
   now skips a safe-navigation call (`!nt_safe_nav`), and the program agrees.

## Change

A call arm for `chunk_while`/`slice_when` with a block on a POLY/UNKNOWN
receiver (no user-defined method of the name, no safe navigation): bind the
receiver, raise Ruby's NoMethodError for nil, call through the narrowed value.
`uses_no_method_error` is set with it.

## Result

`test_safe_nav_chunk_family` BUILDFAIL→**PASS**, byte-identical to CRuby (the
safe-navigation `cw`/`sw`/`to_a` rows and both `runs` calls). Manifest delta is
exactly that program. Expected next adoption: PASS 1,797, BUILDFAIL 176,
REFUSED 7,152.
