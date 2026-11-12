# `test/dir_full_surface`: the five seams behind its `sp_glob` build error

Date: 2026-11-12 (iteration 934). Item: iteration 933 measured
`test/dir_full_surface`'s first build error as

```
Error: expected argument #1 to 'sp_glob' to be String, not Array(String)
```

from its `Dir.glob(["#{dir}/a1", "#{dir}/a2"])` line. The handoff asked: add an
`sp_glob(patterns : Array(String))` overload, re-emit, and re-measure — land it
only if it buys a PASS, otherwise park the bundle with its decomposition.

## Commands

```sh
mkdir -p /tmp/exp/glob-array && cd /tmp/exp/glob-array
cp test/dir_full_surface.rb .
bin/spinel --target crystal dir_full_surface.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr        # the sp_glob error above
# then hand-patch prog.cr (p1.cr, p2.cr) and re-build, re-run
ruby dir_full_surface.rb > ref.out; ./p2.bin > got.out; diff -u ref.out got.out
```

## Measurements

Hand-patching the emitted file with an Array overload alone moves the error to
`Dir.home(ENV["USER"]?)`; patching that moves it past the compiler. So the
program needs FIVE pieces, four of which are latent wrong answers today (not
build errors) that only this program would have shown:

1. **`Dir.glob(array)`** — the reported seam. CRuby concatenates each pattern's
   matches in pattern order, sorted within each pattern, no cross-pattern sort
   and **no dedupe** (probed: `Dir.glob([p, p]).size == 2`). Crystal's own
   `Dir.glob(Enumerable)` exists, so `patterns.flat_map { |p| sp_glob(p) }`
   over the existing single-pattern helper is exactly Ruby's answer.
2. **`Dir.glob(pattern, File::FNM_DOTMATCH)`** — emitted verbatim today, and
   `File::FNM_DOTMATCH` is not a Crystal constant (build error). Probed CRuby:
   `Dir.glob("#{d}/*", FNM_DOTMATCH)` answers `[".", ".hid", "sub", "top"]`
   (CRuby includes the directory itself as `"#{d}/."`; never `".."`), and
   Crystal's `Dir.glob(p, match: File::MatchOptions::DotFiles)` answers the same
   list **without** the `.` entry. `File.match?(seg, ".")` agrees with CRuby's
   fnmatch for `*`, `?`, `.*` and rejects `a*`, so the `"."` entry can be added
   from the final segment. Multi-wildcard patterns (`d/*/*`) get `.` entries at
   the intermediate level too in CRuby (`["./s1", "./y.txt", "s1/x.txt"]`, with
   no `s1/.`), which this slice does not model — the emission is gated to a
   pattern whose static text has every wildcard in its FINAL segment.
3. **`Dir.home(user)`** — emitted verbatim (`Dir.home(ENV["USER"]?)`), and
   Crystal's `Dir.home` takes no argument (build error). CRuby: the passwd home
   for a named user, `ENV["HOME"]` for `nil`, `ArgumentError "user X doesn't
   exist"` for an unknown one, `TypeError "no implicit conversion of Integer
   into String"` for a non-String. Crystal 1.21 has no `System::User` unless
   `require "system/user"` (and then the reader is `home_directory`), but
   `LibC::Passwd` and `LibC.getpwnam_r` are declared; a 3-line `lib LibC`
   reopen for `getpwnam` answers it (probed: `/root`, `nil`, none).
4. **`Dir.empty?` on a REGULAR FILE** — emitted verbatim; Crystal raises
   `File::NotFoundError` where CRuby answers `false` (probed CRuby 4.0:
   `Dir.empty?(file) == false`; a missing path raises `Errno::ENOENT`, which
   `sp_class_of_exc` already renders). A `File.info?` + `directory?` guard fixes
   it (probed).
5. **`Dir.delete` / `Dir.rmdir` answer value** — Ruby answers `0`; Crystal's
   `Dir.delete` answers `Nil`, and the program prints it (CRuby `0`, ours `nil`).
   `(Dir.delete(...); 0)` is Ruby's answer; `test/crystal_stdlib_remaps` (the
   only baselined PASS that calls it) never prints the value.

With all five hand-patched the program's output is byte-identical to CRuby
except for the `.` entry of seam 2 (`["sub", "top.txt"]` vs
`[".", "sub", "top.txt"]`), which the `File.match?` rule then supplies.

## Conclusion

The Array overload alone buys no PASS, and the bundle is five small seams, not
one. All five have a measured, unambiguous rule, and three of them (4, 5 and the
`nil`/`unknown` arms of 3) are latent WRONG ANSWERS rather than build errors, so
they are worth landing on their own. Land all five as one rung; park only the
general multi-wildcard `FNM_DOTMATCH` model (see BLOCKERS).
