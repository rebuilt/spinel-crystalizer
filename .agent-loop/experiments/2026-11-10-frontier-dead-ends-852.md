# 2026-11-10 — frontier re-measurement after the backref ring closed: five dead ends

Item: iteration 852. Frontier item (2)/the build-fail tail. No source change:
each candidate below was measured to need a larger, already-parked model.

## Measured dead ends

1. **`class_eval` with nested TEXT** (`test_class_eval_text_nested`, the 848
   exposure). The analyzer grafts the text and renames its locals
   (`__ev_p1K_11_t2__cbp1K_0`); the nested `class_eval "… T3 = t2 + t"` refers to
   the OUTER text's renamed local, which does not exist in the inner frame. The
   fix is in the analyzer's text grafting, not the emitter.
2. **The `copy_from` cluster** (`array_concat_boxed_into_nilable_number`,
   `array_concat_boxed_numeric_reads`, `concat_value_unheld_receiver`). The
   error is inside Crystal's `Array#concat`: an `Array(Int64)` receiver is given
   an `Array(Int64 | Nil)` argument. That is the parked nil-extension element
   representation, not a concat spelling.
3. **`String#chars` on a `String | Int64` union** (`test_issue_2909`). The
   emitter's union arm (`sp_chars_any`) fires only when
   `cr_value_emitted_union` is true; a destructured block parameter over
   `[["xy", 1]]` is typed UNKNOWN while its emitted type is the union, so the
   poly branch emits `sp_chars_str(s.chars)` and fails to build. Fixing it needs
   the emitted union's member list (parked).
4. **`Dir` reads on a `Dir | Int64` union** (`test_boxed_dir_io_names`). A
   runtime `case` for path/to_path/read/tell/pos/fileno/close builds, but
   Crystal's Dir has only `path`/`read`/`close` — `to_path` is `path`,
   `tell`/`pos` have no position to report, and `fileno` is refused even on a
   TYPED Dir (`method 'fileno' is not available`, the missing-method table). So
   the rung needs Dir position/fileno modelling first.
5. **A top-level instance variable** (7 sole-obstacle programs: `@iv` on
   Ruby's main object). Crystal's main has no object to hold it. A local rewrite
   needs a "written before every read" order proof and a type for the
   uninitialized read; a module class-property needs nilable-read tracking.

## Conclusion

The backref ring (829–850) is closed; the next gains are in the parked models
(boxed-container member list, nil-extension elements, Analyzer class_eval text
grafting, Dir positions). Counts unchanged: **PASS 1,771 / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 197 / REFUSED 7,157**.
