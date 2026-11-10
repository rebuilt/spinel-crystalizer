# `String#each_char` with a block on a DEFINITE String receiver

Date 2026-11-10 (iteration 877). Frontier: STATE iteration 876's item 2 (the
grapheme surface; `grapheme_clusters_alias`).

## Hypothesis

The emitter refused every block form of `each_char` on a definite String
("Crystal's each_char yields Char; Ruby's yields one-character Strings"). The
analyzer rewrites Ruby's `grapheme_clusters`/`each_grapheme_cluster` onto the
chars/each_char machinery, so `grapheme_clusters_alias` — a program whose whole
subject is that alias — stopped on this refusal. Iteration 874's `_iter` helper
already converts each Char to a one-character String, so the definite-String arm
can use it.

## Probes

1. Emitting `sp_each_char_iter(recv) <block>` for a definite String makes
   `grapheme_clusters_alias` byte-identical to CRuby (all three lines: the
   `grapheme_clusters` Array, the block form's accumulator, the blockless
   `.to_a`).
2. The first version (no gate) moved two other REFUSED programs into WORSE
   states, both measured through the corpus harness:
   - `test_each_line_param_shared_handle` REFUSED→**DIFF**: the block stores each
     yielded line into a user object (`part << line`) and the program then
     MUTATES it through `part.lines[0] << "!"`; Ruby's String is mutable, a
     Crystal String is not.
   - `test_string_reopen_call_in_its_body` REFUSED→**BUILDFAIL**: the program
     reopens `class String` with its own `each_char`; Crystal's own stdlib then
     fails (`undefined method 'ascii_number?' for String`) because it calls the
     redefined method internally.
3. Both shapes are detectable before emission, so a conservative pre-scan
   (`cr_scan_str_iter_block_risk`) keeps them refused BY NAME: `reopens_string`
   (the program declares `class String`/`module String`) and
   `str_iter_block_escape` (an each_* block hands its parameter to a call on a
   USER OBJECT).

## Change

The definite-String `each_char` block arm emits
`sp_each_char_iter(<recv>) <block>` (setting `uses_each_byte` for the gated
helper and `uses_no_method_error`); when the new pre-scan flags a program, the
arm keeps a named refusal that names the real hazard ("a block whose String
handle must stay mutable (a user object keeps it, or the program reopens class
String)").

## Result

Three REFUSED→**PASS**: `test_grapheme_clusters_alias`,
`test_isa_narrow`, `test_string_each_char_returns_self`, all byte-identical to
CRuby. `test_each_line_param_shared_handle` and
`test_string_reopen_call_in_its_body` stay REFUSED with the sharper reason.
Manifest delta is exactly those three programs. Expected next adoption:
PASS 1,796, BUILDFAIL 177, REFUSED 7,152.
