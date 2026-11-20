# 2026-11-20 — n7: Ruby's file-open flags word → Crystal's open mode (item n7)

## Question

`File.open(path, File::RDONLY | File::TRUNC)` and every `File.new/open` that
takes a mode the analyzer cannot type as a String are BUILDFAIL/REFUSED: Ruby
opens with an **integer** flags word, Crystal's `File.open`/`File.new` take a
**mode String**. Does Crystal have a spelling for the Ruby integer, and if not,
which integers can be translated exactly?

## Probes (Crystal 1.19.1, CRuby 4.0.9, x86_64-linux)

1. `crystal run /tmp/opencode/exp/n7/fl.cr` — pass a `File::Flags` through:

       Error: expected argument #2 to 'Crystal::System::File.open' to be String, not File::Flags
       Overloads are:
        - Crystal::System::File.open(filename : String, mode : String,
                                     perm : Int32 | ::File::Permissions,
                                     blocking : Bool | ::Nil)

   So `File::Flags` reaches neither `File.open` nor `File.new`: **the whole
   Flags route is impossible**, and the same error prints the `perm` type —
   `Int32 | File::Permissions` — which is why every 3-argument `File.open` is a
   build error today (Ruby's `0o644` emits `420_i64`).

2. `crystal run /tmp/opencode/exp/n7/fd2.cr` (`File.new(3, "r")`, the LibC-open
   route that would keep the integer):

       Error: expected argument #1 to 'File.new' to be (Path | String) or String, not Int32

   Crystal's fd constructor is private (`fd:` named, blocking-only), so
   "open(2) it myself and wrap the fd" is out too. `fd.cr` also shows
   `File::Error.new` has no `os_error:` keyword in 1.19.1.

3. Crystal's own mode grammar — `/nix/store/.../crystal/system/file.cr`,
   `def self.open_flag(mode)`: first character `r`/`w`/`a` (anything else
   raises), then at most one of `+`/`b`/`t`. The flags word it produces is
   therefore one of exactly six values:

       0    r     O_RDONLY
       2    r+    O_RDWR
       577  w     O_WRONLY|O_CREAT|O_TRUNC
       578  w+    O_RDWR|O_CREAT|O_TRUNC
       1089 a     O_WRONLY|O_CREAT|O_APPEND
       1090 a+    O_RDWR|O_CREAT|O_APPEND

   There is no `x`/`x+` in Crystal's grammar, and `b`/`t` add no bit.

4. `ruby /tmp/opencode/exp/n7/tprobe.rb` — what CRuby does with a non-String
   mode (the file exists):

       :sym   => TypeError: no implicit conversion of Symbol into String
       true   => TypeError: no implicit conversion of true into String
       false  => TypeError: no implicit conversion of false into String
       nil    => opened          (nil is the default mode)
       1.5    => opened          (converted with #to_int)
       [0]    => TypeError: no implicit conversion of Array into String

   Note the message names the CLASS except for `true`/`false`, where CRuby
   prints the value.

5. `ruby /tmp/opencode/exp/n7/tprobe2.rb` — `[3, 1025, 65, 512, 128, 64, 1,
   0x200000, 0x200000|577, 0x200001, 4096, 1089, 578].each { File.open(p, m) }`:
   **every one opens.** CRuby hands the integer straight to `open(2)`; it does
   not restrict the word to what a mode string can spell. (An
   `invalid access mode - <n> (rdonly|wronly|rdwr)` ArgumentError exists only in
   the paths that convert the word back to a mode.)

## Conclusion — the design

* `File::RDONLY` and friends are **constants with integer values**: fold them in
  `cr_const_remap` to Ruby's Linux integer (`%ld_i64`), like `File::LOCK_*` and
  `Process::CLOCK_*`, and drop the seven `File::` rows from the refusal table.
  An expression that *uses* the flag as a value (a comparison, a store, a print)
  then sees exactly Ruby's answer.
* At the **`File.open`/`File.new` call** the word must become a mode String:
  - statically-foldable mode argument (an `IntegerNode`, a `File::`/`IO::` flag
    constant, or those joined by `|`/`+`) → the mode literal when the word is one
    of the six, **a named refusal** when it is not;
  - anything else (a boxed slot, a container element, nil, a computed value) →
    the `uses_open_mode`-gated `sp_open_mode(m)`: String answers itself, `SpStr`
    `to_s`, a `to_str`- responder is asked, Int32/Int64 take the six-value map,
    nil is `"r"`, Float goes through `to_i64`, a non-String raises Ruby's
    `TypeError` text from probe 4 (through the emitter's named-error value, the
    idiom `sp_first_count` uses), and a word outside the six raises the
    backend's own `NotImplementedError`;
  - a mode the emitter already spells a String keeps its spelling (Crystal's
    grammar is Ruby's `parse_mode`), which is what keeps the manifest still for
    `File.open(path, "w")`;
  - `perm` gets `(<expr>).to_i32` (probe 1's overload list).

## Measured dead ends

* **Deriving** the mode from `O_ACCMODE` plus the CREAT/TRUNC/APPEND bits is
  WRONG, not just imprecise: flags 1 (`O_WRONLY`) opens without truncating, the
  mode `w` truncates — a silent wrong answer (data loss). Matching only the six
  exact words is the safe rule.
* The **residual this leaves**: a flags word outside the six (`File::CREAT`
  alone, `O_WRONLY|O_TRUNC`, `O_NOCTTY`) is a named refusal when the program
  writes it statically, and the backend's own `NotImplementedError` at run time
  when the program computes it. CRuby opens the file in that case — probe 6:
  `File.open(path, 64)` (O_CREAT alone, so O_RDONLY|O_CREAT) reads the content,
  and `File.open(path, 1.5)` truncates the float to 1 (`O_WRONLY`) and opens
  for writing only. Emitting Ruby's `ArgumentError` text there was measured and
  rejected: CRuby prints no error at all for those words, so a familiar Ruby
  message would hide that the ceiling is Crystal's mode grammar (probes 1 and 2
  show no LibC/fd route exists on 1.19.1). `NotImplementedError` also escapes a
  bare `rescue => e` in both languages, so it cannot be silently swallowed.

## Result

`test/file_open_poly_mode.rb` REFUSED → **PASS**, byte-identical to CRuby
(`diff -u` clean over the 8-line oracle).

Over the 216 programs that mention `File::` flags, `File.open`/`File.new` or
`IO.open`/`IO.new`/`IO.sysopen` (the run `20261120-054418` verdicts against the
same programs re-run at HEAD): **20 PASS held, 1 REFUSED→PASS
(`file_open_poly_mode`), 1 REFUSED→BUILDFAIL (`poly_io_value_names`), 0 new
DIFF, 0 regressions.**

`test/poly_io_value_names.rb` clears the mode seam — its `@fds[k] =
File.open(hp, mode, 0o644)` now emits
`sp_hash_store_any(@fds, k, File.open(hp, sp_open_mode(mode), (420_i64).to_i32))`
— and stops one step later at `sp_box(v)`: a **File value stored in a boxed Hash
carrier** has no `sp_box` overload (`SpValue::Raw` is
`Int64|Float64|String|Symbol|Bool|Nil|SpObject|SpValue|SpStr`, line 692 of
`src/crystal_runtime.h`). That is the parked boxed-value model, not this rung;
the cheapest experiment that would say more is to add one
`def sp_box(v : File) : SpValue` returning `SpValue.new(SpBox.new(v))` and see
whether the read-back `@fds[k].path` reaches `SpBox(File)#val` — but widening
`Raw` itself would touch every exhaustive `case` over a raw value.

Probe 6 (the run-time arms, appended to the emitted program and compared with
CRuby 4.0.9): `sp_open_mode(0/2/577/578/1089/1090)` answer
`r/r+/w/w+/a/a+`, `nil` and `O_LARGEFILE` answer `r`, a String answers itself,
and a Symbol/Array/true answer CRuby's exact
`no implicit conversion of Symbol|Array|true into String` (the class name via
`sp_ruby_class_name`, the booleans by value). Only the `class.name` of those
three differs from Ruby's (`SpNamedError`, the emitter-wide named-error
limitation), and no corpus program reads it here.
