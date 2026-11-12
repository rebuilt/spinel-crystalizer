# Dir open-failure MESSAGE text (iteration 935)

## Hypothesis

`test/dir_entries_children`'s one remaining DIFF line is the text of a failed
`Dir.entries`: the emitted program already raises the right CLASS
(`Errno::ENOENT`, iteration 931's `sp_class_of_exc`), but Crystal's own message
reaches `e.message`:

```
-raised: No such file or directory @ dir_initialize - /tmp/spinel_dir_entries_t/nope
+raised: Error opening directory: '/tmp/.../nope': No such file or directory
```

## Probe (/tmp/exp/dirmsg)

CRuby 4.0.9 vs Crystal 1.21 for `Dir.entries` on a missing path, a regular file
(ENOTDIR) and `Dir.open` on a missing path:

| call | CRuby | Crystal |
|---|---|---|
| `Dir.entries("/nope")` | `No such file or directory @ dir_initialize - /nope` | `Error opening directory: '/nope': No such file or directory` |
| `Dir.entries("/file")` | `Not a directory @ dir_initialize - /file` | `Error opening directory: '/file': Not a directory` |
| `Dir.open("/nope")` | `No such file or directory @ dir_initialize - /nope` | `Error opening directory: '/nope': No such file or directory` |
| `File.read("/nope")` | `No such file or directory @ rb_sysopen - /nope` | `Error opening file with mode 'r': '/nope': No such file or directory` |

So every directory OPEN shares one Crystal prefix, and Ruby's text is
`<reason> @ dir_initialize - <path>`. The File shape has a different prefix
(`Error opening file with mode`) and its own Ruby operation (`rb_sysopen`), so a
rewrite keyed on the directory prefix cannot catch it.

## Change

- `cr_scan_dir_errno`: pre-pass sets `uses_dir_errno` when the program calls
  `Dir.entries`/`children`/`foreach`/`open`/`new`/`each_child`/`each_entry`.
- The `message`/`to_s` arm wraps its non-nil answer in the gated
  `sp_exc_msg_dir`, which parses Crystal's `Error opening directory: '<path>':
  <reason>` (last `': ` separator, so a path containing one still works) and
  renders `<reason> @ dir_initialize - <path>`; any other text is returned
  unchanged.
- The helper is appended only when a message read was emitted in such a
  program (`uses_dir_msg`).

## Result

Manifest delta is exactly `test_dir_entries_children`. The 61-program Dir/IO
subset run reports 12 PASS; the only transitions are that program DIFF→PASS and
`test_dir_full_surface` BUILDFAIL→PASS (iteration 934's gain). No PASS
regression, no new DIFF. Emitted program byte-identical to CRuby.
