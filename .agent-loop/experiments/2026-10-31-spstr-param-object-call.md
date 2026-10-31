# Iteration 367: a String-mutating parameter called with an object is refused by name (2 BUILDFAIL→REFUSED)

## Hypothesis

`def tidy(str); str = str.to_s; str << "!"; ... end` is called with a user
object (`Name`) and with an SpStr. The emitter marks the parameter as an
SpStr-carrying one (the body mutates it with `<<`, which needs the mutable
String representation), so the emitted signature is
`def tidy(str : String | SpStr)` — and the `Name` call site does not build:

```
expected argument #1 to 'tidy' to be (SpStr | String), not Name
```

## Experiments

1. Simply dropping the mark for a parameter that has a non-String call site
   (the obvious fix) makes the signature generic, but the body then fails:
   `str = str.to_s` reassigns the local, so Crystal types it `T | String` and
   `str << "!"` is `undefined method '<<' for String (compile-time type is
   (SpStr | String | Nil))`. Manifest delta two programs, neither gained.
2. Making the body `SpStr.wrap(str.to_s)` does not help: the local is still a
   union with `T`, and the shovel needs a String|SpStr receiver.
3. So the shape genuinely needs per-call-site specialization (a Name call and a
   mutable-String call in one method) with the mutable-String treatment on top
   of the generic parameter — a representation this backend does not carry. The
   mark is dropped AND the call site is named instead:
   "a String parameter that is mutated as a mutable String and also called with
   a non-String value (the emitted String | SpStr signature cannot take the
   object)".

## Result

Manifest delta is exactly the two measured programs, both BUILDFAIL→**REFUSED**
at the offending call line: `test_string_boxed_reader_copied_too_late` and
`test_string_boxed_reader_copy_reopened_dup`. No PASS change, no regression, no
new DIFF. This is honest-refusal progress toward M3 (zero BUILDFAIL: every
program translated correctly or refused by name).

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A parameter that needs the String|SpStr union but is also called with an object
is refused by name rather than shipped as a build error.

Expected at HEAD: PASS 1,252, DIFF 66, BUILDFAIL 303, REFUSED 6,316.
