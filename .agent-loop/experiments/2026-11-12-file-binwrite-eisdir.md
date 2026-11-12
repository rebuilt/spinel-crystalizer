# File.binwrite and Ruby's Errno class names (iteration 931, 2026-11-12)

Item: `test/bundle_file_a` (six bundled file tests, 119 lines), which the
iteration-930 handoff sized as exactly two pieces. Both measured here.

## Hypothesis

1. `File.binwrite(path, s)` has no Crystal class method, so the build stops on
   `undefined method 'binwrite' for File.class`. Emitting `File.write(path, s)`
   followed by `s.bytesize` reproduces Ruby's answer (the byte count).
2. The four `e.class` sites around a File operation on a DIRECTORY print
   Crystal's `IO::Error` / `File::Error` where Ruby prints `Errno::EISDIR`. The
   messages already agree on `Is a directory`, so only the class name differs.

## Commands and results

Hand patch of the emitted `.cr` (before touching the emitter):

```
$ crystal build --release -o bfa.bin bfa.cr && ./bfa.bin > got.out
$ ruby test/bundle_file_a.rb > ref.out
$ diff -u ref.out got.out
SAME
```

The patch was: `sp_file_binwrite(path, s)` (write + `bytesize`) and, inside
`sp_class_of_exc`, an errno rewrite keyed on the message:

```
m = x.message
n = "Errno::EISDIR" if m.includes?("Is a directory")
n = "Errno::ENOENT" if m.includes?("No such file or directory")
```

Crystal's own answers, measured directly:

```
File.write(".", "hello")  -> File::Error  "Error opening file with mode 'w': '.': Is a directory"
File.read(".")            -> IO::Error    "read (.): Is a directory"
```

CRuby 4.0.9:

```
File.write(".", "hello")  -> Errno::EISDIR "Is a directory @ rb_sysopen - ."
File.read(".")            -> Errno::EISDIR "Is a directory @ io_fread - ."
```

## Implementation

- `g.uses_file_binwrite` is set by a new `cr_call_remap` arm for
  `File.binwrite(path, s)` in `argc == 2`, gated on no program class `File` and
  excluding the `perm:` form (a keyword node makes `argc` 3); it emits the
  helper `sp_file_binwrite(path, s : String) : Int64`
  (`File.write(path, s); s.bytesize.to_i64`). A non-String argument stays a
  build error rather than writing a `to_s` that Ruby would reject with a
  TypeError.
- `g.uses_file_errno` is set by a new pre-scan `cr_scan_file_errno` when the
  program contains a `File` `read`/`binread`/`write`/`binwrite` call (the plain
  calls are emitted untranslated, so an emission-time flag would arrive too
  late); `sp_class_of_exc` then rewrites the demangled name from the message for
  EISDIR / ENOENT / EACCES / ENOTDIR.

## Measured trap

The first spelling read `x.message` unconditionally. `sp_class_of_exc` is also
used for NON-exception receivers (`sp_class_of_mut` calls it), and two
baselined PASSes emit it for an `Int64` and a `Dir`:

```
Error: undefined method 'message' for Int64      (test_io_handle_value_surface)
Error: undefined method 'message' for Dir        (test_dir_handle_objects)
```

The arm is now guarded with `x.responds_to?(:message) && (fm = x.message)`,
which narrows the receiver and compiles for every kind. Both programs re-ran
PASS.

## Result

`test/bundle_file_a` BUILDFAIL→**PASS**, byte-identical to CRuby (exit 0).
Manifest delta is exactly 11 programs (every program with a File read/write
call that emits `sp_class_of_exc`): the target plus ten held rows
(`test_dir_full_surface` stays BUILDFAIL at its own `sp_glob` seam; the other
nine hold PASS, measured through `scripts/crystal_corpus.sh`, 10 PASS / 1
BUILDFAIL, no transition but the target). Gate green, no new DIFF.

Counts at HEAD: **PASS 1,862 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 126 /
REFUSED 7,136**.
