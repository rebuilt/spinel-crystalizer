# 2026-11-18 — a Dir/File read out of a mixed literal (iteration 41)

Item: `test/boxed_dir_io_names` (BUILDFAIL at HEAD). The handoff sized it in
three pieces; this note is the discriminating measurement for each.

## Setup

```sh
bin/spinel --target crystal test/boxed_dir_io_names.rb -S > /tmp/opencode/exp/dirio/prog.cr
crystal build --release -o prog.bin prog.cr
```

First build error (HEAD emission):

```
In prog.cr:1765:18
 1765 | p(sp_str_fresh(d.path) == dir)
Error: undefined method 'path' for Int64 (compile-time type is (Dir | Int64))
```

so the whole program stops on the literal read, before any Dir name is reached.

## Piece 1 — the mixed-literal read keeps the element union

`d = [Dir.open(dir), 0][0]` is emitted uncast. `cr_fresh_literal_elem_ty`
(the arm that spells a fresh mixed-literal element's type) reaches

```c
if (!cr_is_scalar_elem(et) && !ty_is_object(et)) { ... cr_map_type ... }
```

and `cr_map_type` answers nothing for `TY_DIR` / `TY_IO` (it ends in
`buf_puts(b, "untyped"); return 0;`), so the cast is dropped and Crystal types
the read `Dir | Int64`.

Measurement: the element is a call on the class's OWN constant (`Dir.open`,
`File.open`), and the emitter spells that call unchanged, so the constant IS the
Crystal type the read answers. Hand-patching `.as(Dir)` / `.as(File)` on the two
reads moved the build past the whole `path`/`to_path`/`read`/`close` surface.
Gate needed: element kind `TY_DIR` with constant `Dir`, or `TY_IO` with constant
`File`, and no program class of that name (`comp_class_index < 0`). `IO.popen`
(a TY_IO element whose constant is not the emitted class) stays uncast.

## Piece 2 — Crystal's `Dir` has no tell/pos/fileno

Ruby's three names are in `cr_dir_known_method`'s allowlist, so the NoMethodError
arm does not claim them and the old `{TY_DIR, "fileno", "Crystal's Dir has no
fileno"}` refusal table only fires for a *definite* TY_DIR receiver — the folded
local emits `d.tell()` and Crystal cannot build.

Probe (`/tmp/opencode/exp/dirio/probe1.cr`, `probe2.cr`):

```crystal
lib LibC
  fun telldir(DIR*) : Long   # Crystal's LibC binds NEITHER fun: `LibC.telldir`
  fun dirfd(DIR*) : Int      # alone is "undefined fun 'telldir' for LibC"
end

class Dir
  def tell : Int64
    raise IOError.new("closed directory") if @closed   # @dir / @closed readable
    LibC.telldir(@dir).to_i64
  end
  def pos : Int64
    tell
  end
  def fileno : Int64
    raise IOError.new("closed directory") if @closed
    LibC.dirfd(@dir).to_i64
  end
end
```

Results, side by side with CRuby on the same directory:

```
                 Crystal reopen        CRuby
read             "."                   "."
tell (after)     1892359007631447973   1892359007631447973
tell (before)    0                     0
fileno.class     Integer               Integer
```

so the reopen answers Ruby's own `telldir(3)` cookie. `probe2.cr` puts the
reopen AFTER the call site and still builds and runs: a class body's position in
the file does not matter, so the reopen can live in the appended helper region
beside `sp_dir_pos_set`.

Trap: `IOError` is **not** a Crystal constant (`Error: undefined constant
IOError`, "Did you mean 'WinError'?"). The emitter already carries the gated
`class IOError < IO::Error` shim (gated on `uses_io_pid || uses_dir_pos_set`,
and again for `uses_file_reopen`); the new block extends that gate, which is
also what makes `sp_dir_pos_set`'s existing `raise IOError.new(...)` buildable —
that helper had never been reached by a corpus program (its only `pos = 0`
program, `test_poly_dir_position_controls`, refuses earlier).

## Piece 3 — `File#read` with no argument

`f.read` was already arm-covered for `srt == TY_IO`, the IO constants and
`cr_recv_is_io_elem` (an all-IO literal read), but NOT for a local whose only
write is a literal read that SELECTS an IO — the fact
`cr_local_folded_elem_ty` already answers for the Dir arms. The arm's gate gains
`cr_local_folded_elem_ty(g, recv) == TY_IO`; the emitted spelling is the
existing `.gets_to_end`.

## Whole-program check

Hand-patching all three pieces into `prog.cr` (`.as(Dir)`, `.as(File)`,
`f.gets_to_end`, plus the `lib LibC` + `IOError` + `class Dir` block):

```
$ crystal build --release -o patch.bin patch.cr && ./patch.bin > got.out
$ ruby test/boxed_dir_io_names.rb > ref.out
$ diff -u ref.out got.out      # (no output)
BYTE-IDENTICAL
```

## Conclusion

Land all three pieces. The manifest delta decides nothing else: no other corpus
program asks `tell`/`pos`/`fileno` of a folded Dir local —
`test_poly_dir_position_controls`, `test_dir_for_fd_and_enumerable` and
`test_io_readiness_and_dir_fd` all refuse on earlier obstacles (keyword
parameters, `Dir.for_fd`), so removing the `fileno` refusal row exposes nothing
at this HEAD.
