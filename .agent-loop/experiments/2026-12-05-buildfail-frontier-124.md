# BUILDFAIL frontier at HEAD 9b77e8d37 + n280 (2026-12-05)

Re-survey of the 130 baselined BUILDFAIL programs through the corpus
harness at the n280 HEAD: 124 still BUILDFAIL, 6 now PASS (the gains of
n274, n275, n278 and n280 plus two rows the 2,682 run already carried).
Every one of the 124 is a SINGLETON first error: there is no cluster >= 2.

## Candidates measured this turn (exactly ONE compile error each)

| program | first error | note |
| --- | --- | --- |
| `test_fallback_block_gets_the_missing_key` | `undefined method '<<' for String` | `sp_arr_delete(names, "bob") { |n| n << "?" }`: the block parameter is the removed/argument object; Ruby's String is mutable, the emitted one is not. Needs the shared-handle model on the delete block parameter (the argument object), not a `+`. |
| `test_embedded_nul_promoted_handle` | `Packed is not a class, it's a annotation` | a user class named `Packed` collides with Crystal's annotation; a `Sp_Packed` rename is mechanical, but GOAL history already measured the next seam (the `"\0" * 8` immutable-String mutation). |
| `test_exc_message_identity_user_equal` | `expected argument #1 to 'AppErr.new' to be (String \| Nil), not SpStr` | a user exception class keeps the message OBJECT in Ruby; the inherited Crystal `Exception#initialize` takes `String?`. Widening + `message` identity is the n547/n559/n561 model. |
| `test_call_operand_conditional_in_order` | `already initialized constant Record::NAMES` | the whole `Record` class (a `Data.define` class reopened by `class Record`) is emitted TWICE; deduplicating class emission is broad. |
| `test_cmethod_self_call_nullable_boxed` | `expected argument #1 to 'raise' to be Exception or String, not Bool` | an arity-check `raise` in a `p(read.reu.nil?)` value position is emitted as `raise X.nil?()`, i.e. the raise swallows the `.nil?` call. An expression-precedence bug in the arity-guard emission. |

## The 124 singletons (first Crystal compile error)

```
test_anon_superclass_user_reflection_method          undefined method 'ancestors' for String (compile-time type is (Mod | String | Nil))
test_arity_keyword_argument_errors                   wrong number of arguments for 'm' (given 3, expected 2)
test_array_arg_through_sequence                      no overload matches 'sp_store_any' with types Array(Int64), String
test_array_concat_boxed_into_nilable_number          expected argument #1 to 'Pointer(Int64)#copy_from' to be Pointer(Int64) or Pointer(NoReturn), not Point
test_array_concat_boxed_symbol                       expected argument #1 to 'Array(Int64 | String)#concat' to be Enumerable(T) or Indexable(T), not (Array(
test_array_fill_boxed_range_poly_recv                expected argument #2 to 'Slice(Int64)#fill' to be Int, not (Float64 | Int32 | Int64)
test_array_ops_boxed_to_ary                          expected argument #1 to 'Array(Int64)#+' to be Array(U), not W
test_bare_call_subclass_reader_over_inherited_def    expected argument #1 to 'Float64#*' to be Float32, Float64, Int128, Int16, Int32, Int64, Int8, UInt128,
test_block_autosplat_collectors                      can't infer block return type, try to cast the block body with `as`. See: https://crystal-lang.org/refe
test_boxed_block_sub_user_method                     'Other#sub' is not expected to be invoked with a block, but a block was given
test_boxed_hash_local_walk_params                    undefined method 'transform_keys' for SpValue (compile-time type is (Hash(SpValue, SpValue) | SpValue))
test_boxed_pair_sym_proc_in_proc                     type must be (Int64 | Nil), not (Array(Int64) | Int64 | Nil)
test_bundle_misc_c_35                                expected argument #1 to 'Array(Int64)#*' to be Int, not String
test_call_arg_int_to_obj_cast                        undefined method 'name' for Wrapper (compile-time type is (Holder | Wrapper))
test_call_operand_conditional_in_order               already initialized constant Record::NAMES
test_call_operand_past_eighth_in_order               expected argument 'reu' to 'Setup.new' to be Int64, not (Int64 | Nil)
test_class_macro_reached_by_forwarding_or_op_assign  can't declare instance variables in Counter because U extends it
test_class_new_default_frozen_empty_hash_const       undefined method 'a' for T (compile-time type is (S | T | U | V))
test_class_object_dispatch_order                     expected argument #1 to 'sp_box' to be A.class, not (A.class | B.class)
test_class_value_dispatch_mixed_arity                wrong number of arguments for 'Tight.tag' (given 1, expected 2)
test_class_value_new_block_param_literal             undefined method '[]' for Pair.class (compile-time type is (Array(Int64) | Pair.class | Point.class))
test_cls_fact_hash_new_default                       undefined method 'foo' for SpValue (compile-time type is (A | SpValue))
test_cmethod_self_call_nullable_boxed                expected argument #1 to 'raise' to be Exception or String, not Bool
test_coerce_factory_and_explicit_call                expected argument #1 to 'sp_box' to be (Bool | Float64 | Int64 | SpObject | SpStr | SpValue | String | 
test_combination_blockless_boxed_enumerator          undefined method 'permutation' for Array(Int64 | String | Symbol)
test_combination_each_spread_value                   undefined method 'combinations' for Int64 (compile-time type is (Array(Int64) | Int64))
test_const_get_literal_resolves                      wrong number of arguments for 'R::Cam.new' (given 1, expected 2)
test_data_ivar_set_value_gc                          undefined method 'a' for SpValue
test_default_arg_cond_handle                         expected argument #1 to 'f' to be (SpStr | String), not (SpStr | Nil)
test_default_reads_param_keyword_hash_positional     wrong number of arguments for 'f_plain' (given 3, expected 1..2)
test_embedded_nul_promoted_handle                    Packed is not a class, it's a annotation
test_env_as_value                                    undefined method '[]?' for SpValue
test_exception_bare_new_in_class_method              expected argument #1 to 'Plain.new' to be (String | Nil), not Symbol
test_exc_message_identity_user_equal                 expected argument #1 to 'AppErr.new' to be (String | Nil), not SpStr
test_extend_module_ivar                              can't declare instance variables in ClassMethods because Win extends it
test_fallback_block_gets_the_missing_key             undefined method '<<' for String
test_fetch_block_ends_in_return                      can't return from captured block, use next
test_float_range_index_boxed                         expected argument #1 to 'Array(Int64)#[]?' to be Int, not (Float64 | Int32)
test_fold_literal_table_empty_row                    expected argument #1 to 'Array(SpValue)#+' to be Array(Int64), not (Array(Int64) | Array(SpValue))
test_harness_batch_2453_2456                         expected argument #1 to 'Time#-' to be Time, Time::MonthSpan or Time::Span, not String
test_hash_block_valued_next                          expected argument #1 to 'Hash(Symbol, Int64)#update' to be Symbol, not Hash(Symbol, Int64)
test_hash_chunk_pair_params                          undefined method 'even?' for Symbol (compile-time type is (Int64 | Symbol))
test_hash_each_value_into_mutable_string_param       expected argument #2 to 'Hash(String, String)#[]=' to be String, not SpStr
test_hash_local_widened_past_initializer             expected argument #1 to 'Hash(Symbol, String)#[]=' to be Symbol, not (String | Symbol)
test_hash_store_boxed_returns                        expected argument #2 to 'Hash(String, Int64)#[]=' to be Int64, not String
test_hash_store_via_local_from_param_element         undefined method '[]=' for Symbol
test_index_opw_local_hash_recv_root                  expected argument #1 to 'Int64#+' to be Int64, not (Int64 | String)
test_int_step_blockless_enumerator                   undefined method 'upto' for String
test_int_step_rational                               expected argument #1 to 'Int64#+' to be Float32, Float64, Int128, Int16, Int32, Int64, Int8, UInt128, U
test_issue_3046                                      undefined constant Process::PRIO_PROCESS
test_issue_3064                                      expected argument #1 to 'Int64#>=' to be Float32, Float64, Int128, Int16, Int32, Int64, Int8, Number, U
test_issue_3100                                      expected block to return V | W, not (Float64 | Int64)
test_issue_3303_paren_write_poly_shift               expected argument #1 to 'sp_shift_any' to be Array(T) or Hash(K, V), not SpValue
test_local_read_before_widen                         undefined method '[]' for Int64
test_loop_value_break_classes                        undefined method 'map' for Nil (compile-time type is (Found | Nil))
test_merge_block_value_setup_per_pair                expected argument #1 to 'Hash(String, Int64 | String)#update' to be String, not Hash(String, Int64 | St
test_merge_boxed_keyword_source_through_param        Hash(String, Array(Int64)) can't be merged into Hash(String, String)
test_method_query_leaves_target_unreached            undefined method 'method' for Case
test_module_method_call_per_includer                 expected argument #1 to 'Foo#show' to be Pt, not Int64
test_mutable_string_container_shapes                 expected argument #1 to 'Int64#<<' to be Int, not String
test_nested_class_named_like_untabled_builtin        undefined method 'synchronize' for G::T::MonitorTrace::Monitor
test_nilable_int_slot_boxed_nil                      expected argument #1 to 'Int64#<' to be Float64, Int64 or Number, not (Float64 | Int64 | String)
test_nilclass_bool_ops_conversions                   undefined method '&' for Nil
test_nonlocal_return_in_block_of_non_yielding_method 'Http#request' is not expected to be invoked with a block, but a block was given
test_nullable_array_keyword_box                      can't restrict Nil to Array(String)
test_numeric_compare_object_without_coerce           expected argument #1 to 'Float64#<' to be Float32, Float64, Int128, Int16, Int32, Int64, Int8, Number, 
test_object_array_walk_param                         undefined method '[]?' for H
test_ordered_string_recv_byte_face_writeback         instance variable '@ended' of Ender must be Array(SpValue), not SpValue
test_own_def_overrides_module_reader                 undefined method '-' for Nil (compile-time type is (Int64 | Nil))
test_param_nil_default_narrowed                      expected argument 'line' to 'Place.new' to be Int64, not Nil
test_poly_aref_struct_class_beside_instance_new      undefined method '[]' for Pair.class (compile-time type is (Pair.class | Point.class))
test_poly_arm_arity_count                            wrong number of arguments for 'A#n' (given 1, expected 2)
test_poly_arm_keyword_hash_beside_default_root       undefined method 'match' for Int64 (compile-time type is (Int64 | Other | Probe))
test_poly_array_push_with_user_push                  expected argument #1 to 'sp_store_any' to be Array(Int64), not (Array(Int64) | Array(String))
test_poly_aset_bool_into_typed_int                   expected argument #2 to 'Memory#[]=' to be (Int64 | Nil), not Bool
test_poly_attr_reader_shadows_builtin                expected argument #1 to 'sp_first_any' to be Array(T), Hash(K, V) or Range(B, E), not SpValue
test_poly_blockless_map_enum                         'Array(Int64)#map' is expected to be invoked with a block, but no block was given
test_poly_call_unanswered_unrelated_class            undefined method 'build' for Array(Item) (compile-time type is (Array(Item) | Rel))
test_poly_dispatch_boxed_reader_arg                  expected argument #1 to 'Shell#say' to be String, not (String | Nil)
test_poly_dispatch_yield_method                      'B#go' is not expected to be invoked with a block, but a block was given
test_poly_each_struct_elsewhere                      expected argument #1 to 'Int64#+' to be Float32, Float64, Int128, Int16, Int32, Int64, Int8, UInt128, U
test_poly_hash_index_dispatch                        expected argument #1 to 'Array(Int64)#[]?' to be Int or Range(B, E), not (String | Nil)
test_poly_operator_param_held_classes                expected argument #1 to 'String#+' to be Char or String, not Int64
test_poly_recv_aset_poly_key                         expected argument #1 to 'Hash(String, Int64 | String)#[]=' to be String, not (Int64 | String)
test_poly_string_method_vs_class_method              undefined method 'reverse' for Foo.class (compile-time type is (Foo.class | String))
test_poly_str_search_oint_beside_user_method         undefined method 'include' for String.class
test_predicates_on_boxed_array                       undefined method 'map' for Int64 (compile-time type is (Array(Array(Int64 | String)) | Int64 | Nil))
test_process_daemon                                  undefined method 'daemon' for Process.class
test_ptr_array_push_poly_value                       undefined method 'm' for SpValue
test_push_through_boxed_param_into_literal           expected argument #1 to 'Array(Int64)#push' to be Int64, not String
test_raise_boxed_cause                               expected argument #1 to 'sp_box' to be (Bool | Float64 | Int64 | SpObject | SpStr | SpValue | String | 
test_range_overlap_array_flatten_depth               wrong number of arguments for 'Array(Array(Array(Array(Array(Int64) | Int64) | Int64) | Int64))#flatten
test_range_poly_elem_ends                            expected argument #1 to 'String#<' to be String, not (String | Symbol)
test_range_sum_empty_float_seed                      expected argument #1 to 'Float64#+' to be Float32, Float64, Int128, Int16, Int32, Int64, Int8, UInt128,
test_respond_to_boxed_regexp                         no overload matches 'String#match' with type String
test_respond_to_poly                                 undefined method 'to_css' for String
test_rest_param_reassigned                           no overload matches 'sp_store_any' with types Array(Int64), Symbol
test_ruby_version_value                              undefined constant RUBY_VERSION
test_safe_nav_push_nil_array                         expected argument #2 to 'sp_store_any' to be Array(Int64), not (Array(Array(Int64)) | Array(Float64) | 
test_scan_subject_coerce_in_block                    expected argument #1 to 'Int64#+' to be Float32, Float64, Int128, Int16, Int32, Int64, Int8, UInt128, U
test_scan_subject_yield_in_block                     expected argument #1 to 'Array(String)#<<' to be String, not SpStr
test_setjmp_local_volatile                           expected argument #1 to 'Context#user=' to be Int64, not (Int64 | Nil)
test_setter_nullable_result                          expected argument #1 to 'assign_integer' to be Writer, not Nil
test_share_stub_raise_target_handle                  expected argument #1 to 'Widget#code=' to be String, not SpStr
test_splat_into_fixed_arity_builtin                  expected argument #1 to 'Symbol#<' to be Symbol, not Int32
test_srange_step_enum_roots                          undefined method '>' for SpStr
test_step_boxed_nil_limit_endless                    expected argument #1 to 'Int64#>' to be Int64 or Number, not (Int64 | Nil)
test_strarray_push_handle_gc                         expected argument #1 to 'sp_shovel_any' to be (SpStr | String), not (Int64 | SpStr)
test_string_handle_assign_raise_gate                 undefined method 'to_json' for Int64
test_string_handle_initialize_arms                   expected argument #1 to 'K0.new' to be String, not SpStr
test_string_ivar_sequence_value                      instance variable '@r' of H must be (SpStr | String), not Nil
test_string_range_dependent_default_roots            can't restrict Int32 to Int64
test_string_range_shared_ends_enum                   expected argument #1 to 'Int64#<' to be Int64 or Number, not (Int64 | SpStr)
test_str_param_borrow                                expected argument #1 to 'Int64#+' to be Int32 or Int64, not (Bool | Int32 | Int64)
test_struct_attr_accessor_dynamic_new                wrong number of arguments for 'Tok.new' (given 1, expected 2)
test_struct_class_aref_arity_guard_scope             undefined method '[]' for S.class
test_sum_block_nil_coercion                          expected argument #1 to 'Int64#+' to be Float64, not (Float64 | Nil)
test_super_arg_handle_pull                           expected argument #1 to 'P#m' to be String, not SpStr
test_time_new_year_string                            expected argument #1 to 'Time.new' to be LibC::Timespec, not String
test_toplevel_self_main                              type must be Array(String), not (Array(String) | Nil)
test_typed_array_read_asks_the_receiver_class        expected argument #1 to 'Array(Int64)#unshift' to be Int64, not String
test_user_eq_hash_operand                            expected argument #1 to 'Expect.new' to be SpValue, not Hash(String, String)
test_value_leaves_logic                              expected argument #1 to 'sp_shovel_any' to be Array(Int64), not (Array(Int64) | Bool)
test_yield_receiver_builtin_array_hash_string_more_shared undefined method 'fetch_values' for Array(Int64)
```

Reproduce: `awk '$1=="BUILDFAIL"{print "test/" substr($2,6) ".rb"}'
test/crystal_corpus_baseline.txt > /tmp/bf.txt && bash scripts/crystal_corpus.sh
/tmp/bf.txt /tmp/bf 12 && bash scripts/crystal_buildfail_survey.sh /tmp/bf`.
