# Iteration 392: a String bang mutator on an untracked array element is refused (1 BUILDFAIL→REFUSED)

## Hypothesis

`a = "x,y".split(","); a[0].upcase!` fails with `undefined method 'upcase!' for
String`: Ruby mutates the element in place, while the emitted element is an
immutable Crystal String, so the mutation would be lost to a copy (the test's own
comment says the shape is "Refused"). Iteration 367's broad refusal for bang
mutators regressed seven PASSes because it could not see the mutable-String
tracking; the narrow question here is an array ELEMENT read.

## Experiment

The refusal now fires only when the receiver is an index read of a LOCAL array
that is not registered as SpStr-holding (`spstr_arrays`/`spstr_maybe`), whose
analyzer kind is a String or poly array, and the call is not SpStr-read and not a
user method. Manifest delta is exactly one program:
`test_string_split_element_read_mutation` BUILDFAIL→**REFUSED**. A targeted run
confirms it; every other program is byte-identical (in particular
`test_string_alias_out_of_container`, whose `rows[0].upcase!` runs on an SpStr
array, keeps its PASS).

## Result

One honest refusal, no PASS change, no regression, no new DIFF.
Full gate: GATE: green.

## Conclusion

A bang mutator on a String array element the SpStr tracking does not carry is
named by the array's own tracking facts, not by the receiver's analyzer kind.

Expected at HEAD: PASS 1,265, DIFF 66, BUILDFAIL 286, REFUSED 6,320.
