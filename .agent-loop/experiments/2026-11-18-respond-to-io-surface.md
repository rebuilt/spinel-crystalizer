# 2026-11-18 (iter 44) — respond_to? on an IO receiver: the IO surface

Target: `test/io_respond_to_winsize_no_console` (the last measured respond_to?
family singleton). CRuby's answer, twice `[false, false]`:

```
r, w = IO.pipe
p [r.respond_to?(:winsize), r.respond_to?(:winsize=)]
p %i[winsize winsize=].map { |m| $stdout.respond_to?(m) }
```

Refusal today (3 sites, one per call): `method 'respond_to?' is not available
on this receiver (Crystal's Object has no such method)` — the census arm maps
no IO kind (`cr_respond_kind_cls` returns NULL for `TY_IO`).

## What the emitter already does (probe, no source change)

`/tmp/exp/io-respond/p1.rb` (`p r.sync`, `p $stdout.sync`) and `p2.rb`
(`%i[winsize winsize=]` + `.map { |m| m.to_s }`) both emit and build:

- `$stdout` → `STDOUT`, `.sync` → `SYNC?` — so the std streams are ordinary
  `TY_IO` call receivers (`cr_recv_is_io_const` names STDOUT/STDERR/STDIN and
  the three globals).
- `%i[a b]` → `[:a, :b]` and `.map { }` over it is claimed — so piece (2) does
  NOT need any `%i[]` work, only a runtime-name `respond_to?`.
- `r, w = IO.pipe` emits `__sp_mw0 = IO.pipe(); r = sp_masgn_at(__sp_mw0, 0)` —
  the write is a MultiWriteNode target, NOT a LocalVariableWriteNode, so
  `cr_local_write_call`/`cr_local_single_write_value` cannot see it and
  iteration 536's `cr_recv_is_io_pipe_element` (which asks for
  `pair = IO.pipe; w = pair[1]`) does not cover the masgn form.

## Why the census cannot answer IO (measurement)

`src/builtin_arity.inc` carries 14 rows for `"IO"` and they are ALL `BAC`
(class methods); IO's instance surface lives under `"File"`. Measured the File
rows against CRuby's `File.instance_methods`: 18 names Ruby answers true for
are ABSENT from the rows (`gets print printf puts pwrite read_nonblock readline
readpartial sysread sysseek syswrite wait write write_nonblock fcntl ioctl
pread set_encoding_by_bom`) and one (`pathconf`) is present that File does not
answer publicly — so the File rows are neither an IO surface nor a complete
File surface. `TY_IO` is documented as "a File/IO handle" (`src/types.h:167`),
so the analyzer cannot tell an IO from a File either.

## The surface that IS exact (measured against the corpus's CRuby 4.0.9)

For a pipe end `r`, over the candidate set
`IO.instance_methods ∪ Enumerable.instance_methods ∪ Object.instance_methods
∪ private lists ∪ the io/console hook names` (every name Ruby could answer, so
no name outside it can be an IO method):

```
r.respond_to?(n)      ==  IO_own(77) ∪ Enumerable(61) ∪ Object_public   (0 mismatches)
r.respond_to?(n, 1)   ==  the same ∪ Object pub+priv(126)              (0 mismatches)
```
`IO.private_instance_methods(false)` is `initialize initialize_copy`, both in
Object's private list, and `Enumerable.private_instance_methods` is empty — so
Object's private surface alone finishes the include_all answer.
Every one of the 77 + 61 names was checked individually: all true.
The io/console hooks (`winsize winsize= raw cooked raw! cooked! getch noecho
console? iocons?`) are all FALSE — and `require "io/console"` FLIPS
`$stdout.respond_to?(:winsize)` to true, so the fold must stand down for a
program that requires it (the emitter drops a `require`, so the fold would
otherwise ship CRuby's opposite answer).

The 77-name and 61-name lists are generated from that measurement (sorted, in
`/tmp/exp/io-respond/io_lists.inc`) and embedded as data, in the style of
`cr_dir_known_method`.

## Design decided by the measurements

Claim only what is provable, so the answer is exact rather than a guess about
which IO-ish class the handle is (File/StringIO/ARGF/socket all share `TY_IO`):

1. `cr_recv_is_plain_io` — the receiver is one of the three stdio streams
   (constant or global, and the program never WRITES `$stdout`/`$stderr`/
   `$stdin`), an `IO.pipe` end (the `pair[1]` form iteration 536 added, the
   direct `IO.pipe[i]` read, or the `r, w = IO.pipe` masgn form), an
   `IO.new/open/for_fd/popen/sysopen` handle, or a single-write local bound to
   one of those. File/StringIO/ARGF/socket receivers keep the refusal.
2. `cr_respond_io_static` — literal name: `cr_io_surface_method(name)` ∪
   `object_public_method_name` ∪ a program `class IO` reopen ∪ a program method
   on Object, plus Object's private surface and every top-level def to
   include_all. Exact false otherwise. Refused when the program requires
   `io/console`.
3. `sp_io_respond_to(io : IO, name : String)` — a gated runtime helper for a
   COMPUTED name (a Symbol or String value), the same list emitted as
   `SpRespondIO`; claimed only for a one-argument call on a provably plain IO,
   and stood down when the program defines a method on Object (the emitted
   table cannot carry it).

## Outcome (landed, iteration 44)

The io/console stand-down needed one more measurement. The first form walked
the node table for a `require` `CallNode` (and then for a `LoadNode`), and the
probe `require "io/console"; p $stdout.respond_to?(:winsize)` EMITTED `false`
where CRuby answers `true`: the parse stage resolves a require into the load
graph and marks the feature, dropping no node — 17 nodes for that program, no
`LoadNode`, no `require` call. The fact is only visible in the loader's
registry, so the stand-down is `sp_feature_required("io/console")`
(`src/compiler.h`; the analyzer reads the same registry for `winsize` at
`analyze_infer.c:4076`), which records transitive requires too. With that the
probe refuses again, and `test/io_console_respond_to` — which really does
require the library and so asks for `true` — keeps its refusal.

Shape left refused on purpose: a COMPUTED name whose value is a String HELD IN
A LOCAL (`s = "sync"; r.respond_to?(s)`) — the analyzer types the read
`TY_STRBUF`, which `cr_respond_name_is_symbolish` does not claim. It is a
correct answer the corpus does not ask for, and widening the domain is not
worth the emission risk on the 231 other `respond_to?` programs.

Measured: `test/io_respond_to_winsize_no_console` REFUSED -> PASS,
byte-identical to CRuby (`[false, false]` twice); manifest delta exactly that
one program (2,268 emitted / 9,159); the 17-program
`respond_to?`-and-IO/File/STD subset reports exactly one status move (that
one) over the committed baseline. Gate green — build, refusal gate, manifest,
inventory (32 rows clean), difference ledger `agree=125 refuse=16 diverge=0`
with the new `respond_to_io_surface` expect_agree row.
