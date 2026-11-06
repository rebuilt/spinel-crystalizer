# A method Dir does not define raises Ruby's NoMethodError instead of failing the build

(iteration 776, 2026-11-06)

## Item

`test_boxed_dir_inspect` (`undefined method 'no_such_method' for Dir`, a Crystal
build error): the program calls a method Dir does not define and rescues it,
printing the message.

## Measurement

Ruby answers `NoMethodError: undefined method 'no_such_method' for an instance
of Dir` (verified against the system Ruby). Crystal refuses to build. Every
other line of the program already worked (the Dir read from a mixed array, the
typed `#<Dir:PATH>` inspect, `class Dir`, the class name, the array/hash
renders, and the close/rmdir tail). The receiver's analyzer type is the
array-element union (`d = [h, 0][0]`), so the arm also needs the locally folded
element type: the write is emitted as `d = h`, whose type IS Dir.

## Change

- `cr_dir_known_method` lists Ruby's Dir own methods plus the Enumerable/Object
  surface it inherits; anything outside it is not a real Dir method.
- A call on a Dir-typed receiver (directly, or through a local whose single
  write folds to the selected element — `cr_local_folded_elem_ty`) whose name is
  not a program method and not in that list is emitted as
  `raise SpNamedError.new("NoMethodError", "undefined method '<name>' for an
  instance of Dir")`, Ruby's exact message.

## Result

Manifest delta exactly ONE program: `test_boxed_dir_inspect`
BUILDFAIL->**PASS**, byte-identical to CRuby. No PASS regression, no new DIFF.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,685 / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 232 / REFUSED 7,208**.
