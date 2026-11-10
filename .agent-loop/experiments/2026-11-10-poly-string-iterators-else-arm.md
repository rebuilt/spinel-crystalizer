# The poly block-form String iterators: the receiver's own method as the else arm

Date 2026-11-10 (iteration 874). Frontier: STATE iteration 873's item 1 (the
poly block-form `each_char`/`each_byte`/`each_line`/`each_grapheme_cluster`
dispatch, which iteration 873 reverted the grapheme prelude for).

## Hypothesis

A block-taking `each_char`/`each_byte`/`each_line` on a POLY receiver is emitted
as `sp_each_<name>(recv).each { }`, where the helper has a String arm and a
generic arm that RAISES Ruby's NoMethodError. A user class defining the same
name (packages/stringio's `StringIO#each_char`) is then never called, and
`each_grapheme_cluster` had no helper at all (Crystal's `each_grapheme` yields a
Char; Ruby's yields a one-grapheme String).

## Probes

1. A `&`-block helper can classify at run time and still compile for every
   instantiation:

       def f(x, &)
         if x.is_a?(String)        then x.each_char { |c| yield c.to_s }
         elsif x.is_a?(SpStr)      then x.to_s.each_char { |c| yield c.to_s }
         elsif x.responds_to?(:each_char) then x.each_char { |c| yield c }
         else raise "undefined method 'each_char' for #{x.class}"
         end
         x
       end

   Probed over a String, a `true ? "xy" : 42` union and a user class: all three
   take their own arm, and `responds_to?` is compile-time, so the `x.each_char`
   in its branch is not type-checked for the member that lacks it.
2. A FIRST attempt with separate `String`/`SpStr` OVERLOADS and a generic
   `x.each_byte { }` arm regressed `test_poly_each_byte` PASS→BUILDFAIL: its
   receiver is an emitted union `(Int64 | String)`, and the generic arm's
   `x.each_byte` does not compile for the Int64 member. The `responds_to?` form
   above replaces the overloads and fixes that case.

## Change

The poly block form emits `sp_<name>_iter(<recv>) <block>`; the gated prelude
gains one `_iter` helper per name (`each_byte`, `each_codepoint`, `each_char`,
`each_line`, `each_grapheme_cluster`) with the String / mutable-String / own-
method / NoMethodError arms above, each answering the receiver (Ruby's `self`).
`each_grapheme_cluster` joins the arm's name list, so a poly receiver no longer
reaches the raw (non-existent) method. The blockless forms keep their Array
helpers, which gain `SpStr` arms (a mutable String used to raise NoMethodError).

## Result

`test_poly_string_iter_user_owns_name` BUILDFAIL→**PASS**, byte-identical to
CRuby (9 lines: `count_chars`/`sum_bytes`/`lines`/`graphemes` over a String, a
`Chars` user object and a mutable String). The three other changed programs
(`test_container_read_blockless_enumerator`, `test_each_codepoint_with_index_boxed`,
`test_poly_each_byte`) all held PASS. Manifest delta exactly those four
programs. Expected next adoption: PASS 1,792, BUILDFAIL 178, REFUSED 7,155.
