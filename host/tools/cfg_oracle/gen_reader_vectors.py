# SPDX-License-Identifier: GPL-3.0-only
"""Hand-written reader vectors (invented names only). Expected values come from oracle_reader.run_case, i.e. Klipper's own
configfile.py. Modes: --update, --check, --catalogue, --interp-diff.   python3 -I -X utf8 gen_reader_vectors.py <mode>"""
import hashlib, json, os, platform, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common
import oracle_reader

OUT = os.path.join(common.HOST, 'test', 'cfg', 'vectors')
MANIFEST = os.path.join(common.HOST, 'test', 'cfg', 'vectors.sha256')
GROUPS = ('parser', 'include', 'autosave')
HDR = ('\n#*# <---------------------- SAVE_CONFIG ---------------------->\n'
       '#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n')
MAIN = '/v/printer.cfg'
CASES = {g: [] for g in GROUPS}


def add(group, cid, text=None, files=None, main=MAIN):
    f = {} if files is None else dict(files)
    if text is not None:
        f[main] = text
    CASES[group].append({'id': cid, 'files': f, 'main': main})


def block(body):
    """An autosave block: header, then every line prefixed '#*# '."""
    return HDR + ''.join(('#*# ' + l).rstrip() + '\n' for l in body.split('\n')) if body else HDR


def build_parser():
    P = lambda cid, text, **kw: add('parser', cid, text, **kw)
    # plain structure
    P('plain_basic', '[alpha]\nbeta_opt: 1\ngamma = 2\n')
    P('plain_two_sections', '[alpha]\nx: 1\n[beta]\ny: 2\n')
    P('plain_empty_file', '')
    P('plain_only_newline', '\n')
    P('plain_only_comment', '# nothing here\n')
    P('plain_no_final_newline', '[alpha]\nx: 1')
    P('plain_section_no_options', '[alpha]\n[beta]\nx: 1\n')
    P('plain_uppercase_option', '[alpha]\nBeta_Opt: V\n')
    P('plain_uppercase_section_kept', '[Alpha]\nx: 1\n[alpha]\ny: 2\n')
    P('plain_value_with_equals', '[alpha]\nx: a=b:c\ny = d:e=f\n')
    P('plain_empty_value', '[alpha]\nx:\ny =\nz: \n')
    P('plain_key_with_spaces', '[alpha]\nmy opt : 1\nother   =   spaced   \n')
    P('plain_unicode_names', '[alpha]\nÄbc: 1\nİstanbul: 2\nß: 3\n')
    P('plain_unicode_value', '[alpha]\nx: café ☃\n')
    P('plain_delim_eq_before_colon', '[alpha]\nx=1:2\ny:1=2\n')
    P('plain_delim_colon_in_name_blocked', '[alpha]\na:b=c\n')
    P('plain_many_options', '[alpha]\n' + ''.join('opt%02d: %d\n' % (i, i) for i in range(30)))
    # duplicates
    P('dup_option_same_section', '[alpha]\nx: 1\ny: 2\nx: 3\n')
    P('dup_option_case_variants', '[alpha]\nX: 1\nx: 2\n')
    P('dup_section_reopened', '[alpha]\nx: 1\n[beta]\ny: 1\n[alpha]\nz: 2\nx: 9\n')
    P('dup_section_adjacent', '[alpha]\nx: 1\n[alpha]\nx: 2\n')
    # comments
    P('comment_full_line_hash', '[alpha]\n# note\nx: 1\n')
    P('comment_full_line_semicolon', '[alpha]\n; note\nx: 1\n')
    P('comment_hash_glued_in_value', '[alpha]\nx: 1#2\ny: abc#def ghi\n')
    P('comment_hash_spaced_in_value', '[alpha]\nx: 1 # two\n')
    P('comment_hash_at_value_start', '[alpha]\nx: #1\ny: 2\n')
    P('comment_hash_in_section_line', '[alpha] # c\nx: 1\n')
    P('comment_hash_in_option_name', '[alpha]\nx#y: 1\nz: 2\n')
    P('comment_semicolon_glued', '[alpha]\nx: 1;2\n')
    P('comment_semicolon_after_space', '[alpha]\nx: 1 ;2\n')
    P('comment_semicolon_after_tab', '[alpha]\nx: 1\t;2\n')
    P('comment_semicolon_column0', '[alpha]\nx: 1\n;y: 2\nz: 3\n')
    P('comment_semicolon_in_section_line', '[alpha] ;c\nx: 1\n')
    P('comment_semicolon_glued_section', '[alpha];c\nx: 1\n')
    P('comment_hash_indented_line', '[alpha]\nx: 1\n  # note\ny: 2\n')
    P('comment_indented_semicolon_line', '[alpha]\nx: 1\n  ; note\ny: 2\n')
    P('comment_both_hash_first', '[alpha]\nx: 1 # a ; b\n')
    P('comment_both_semicolon_first', '[alpha]\nx: 1 ; a # b\n')
    P('comment_in_include_line', '[alpha]\nx: 1\n[include none.cfg] # nothing\n', files={'/v/none.cfg': '[beta]\ny: 1\n'})
    P('comment_hash_makes_header_vanish', '#[alpha]\nx: 1\n')
    # continuation
    P('cont_space', '[alpha]\ngcode:\n  one\n  two\n')
    P('cont_tab', '[alpha]\ngcode:\n\tone\n\ttwo\n')
    P('cont_first_value_nonempty', '[alpha]\ngcode: head\n  one\n  two\n')
    P('cont_mixed_indent_depth', '[alpha]\ngcode:\n  one\n      deeper\n \tshallow\n')
    P('cont_blank_line_inside', '[alpha]\ngcode:\n  one\n\n  two\n')
    P('cont_blank_lines_trailing', '[alpha]\ngcode:\n  one\n\n\n[beta]\nx: 1\n')
    P('cont_blank_line_with_spaces', '[alpha]\ngcode:\n  one\n   \n  two\n')
    P('cont_hash_line_space_indented', '[alpha]\ngcode:\n  one\n  # note\n  two\n')
    P('cont_hash_line_tab_indented', '[alpha]\ngcode:\n\tone\n\t# note\n\ttwo\n')
    P('cont_semicolon_line_tab_indented', '[alpha]\ngcode:\n\tone\n\t; note\n\ttwo\n')
    P('cont_tab_hash_adds_blank_line', '[alpha]\ng:\n\t# note\n\tbody\n')
    P('cont_tab_semicolon_adds_nothing', '[alpha]\ng:\n\t; note\n\tbody\n')
    P('cont_space_hash_adds_blank_line', '[alpha]\ng:\n  # note\n  body\n')
    P('cont_hash_line_column0_after_value', '[alpha]\ng:\n  one\n# note\n  two\n')
    P('cont_semicolon_line_column0_after_value', '[alpha]\ng:\n  one\n; note\n  two\n')
    P('cont_hash_glued_inside_value', '[alpha]\ng:\n  one#x\n  two\n')
    P('cont_semicolon_after_space_inside', '[alpha]\ng:\n  one ;x\n  two\n')
    P('cont_semicolon_glued_inside', '[alpha]\ng:\n  one;x\n  two\n')
    P('cont_jinja_like', '[alpha]\ngcode:\n  {% set a = 1 %}\n  M117 {a}\n')
    P('cont_colon_in_continuation', '[alpha]\ngcode:\n  a: b\n  c = d\n')
    P('cont_header_like_line_indented', '[alpha]\ng:\n  [beta]\n  x\n')
    P('cont_after_empty_option', '[alpha]\nx:\n  y: 1\n')
    P('cont_same_indent_is_option', '[alpha]\n x: 1\n y: 2\n')
    P('cont_deeper_indent_after_indented_option', '[alpha]\n x: 1\n   more\n y: 2\n')
    P('cont_first_option_indented', '[alpha]\n  x: 1\ny: 2\n')
    P('cont_aliases_list', '[alpha]\naliases:\n  a=P1,\n  b=P2,\n  c=P3\n')
    P('cont_aliases_blank_between', '[alpha]\naliases:\n  a=P1,\n\n  b=P2\n')
    P('cont_aliases_tab_hash_between', '[alpha]\naliases:\n\ta=P1,\n\t# c\n\tb=P2\n')
    P('cont_aliases_semicolon_between', '[alpha]\naliases:\n\ta=P1,\n\t;c\n\tb=P2\n')
    P('cont_nbsp_continuation', '[alpha]\ng:\n one\n two\n')
    P('cont_nbsp_value_trim', '[alpha]\nx:  v \n')
    P('cont_u2028_in_value', '[alpha]\nx: a b\ny: 2\n')
    P('cont_u2028_as_indent', '[alpha]\nx: 1\n y\nz: 2\n')
    P('cont_u2029_in_value', '[alpha]\nx: a b\n')
    P('cont_formfeed_in_value', '[alpha]\nx: a\x0cb\ny: 2\n')
    P('cont_formfeed_as_indent', '[alpha]\nx: 1\n\x0cy\n')
    P('cont_x1c_in_value', '[alpha]\nx: a\x1cb\n')
    P('cont_x1c_as_indent', '[alpha]\nx: 1\n\x1cy\n')
    P('cont_x85_in_value', '[alpha]\nx: a\u0085b\n')
    # headers
    P('hdr_spaces_inside', '[ alpha ]\nx: 1\n')
    P('hdr_space_only', '[ ]\nx: 1\n')
    P('hdr_junk_after', '[a] junk\nx: 1\n')
    P('hdr_bracket_inside', '[b] c]\nx: 1\n')
    P('hdr_double_close', '[a]]\nx: 1\n')
    P('hdr_empty_brackets_error', '[alpha]\nx: 1\n[]\ny: 2\n')
    P('hdr_empty_brackets_first', '[]\nx: 1\n')
    P('hdr_indented', '[alpha]\nx: 1\n  [beta]\ny: 2\n')
    P('hdr_indented_first_line', '  [alpha]\nx: 1\n')
    P('hdr_default', '[DEFAULT]\nd: 1\n[alpha]\nx: 2\n')
    P('hdr_default_after', '[alpha]\nx: 2\n[DEFAULT]\nd: 1\n')
    P('hdr_default_lowercase_is_ordinary', '[default]\nd: 1\n')
    P('hdr_default_reopened', '[DEFAULT]\na: 1\n[alpha]\nx: 1\n[DEFAULT]\nb: 2\n')
    P('hdr_default_overridden_in_section', '[DEFAULT]\nx: 1\n[alpha]\nx: 2\ny: 3\n')
    P('hdr_with_colon_and_space', '[gcode_macro MY_MACRO]\ngcode:\n  M117 hi\n')
    P('hdr_trailing_spaces', '[alpha]   \nx: 1\n')
    P('hdr_tab_inside', '[a\tb]\nx: 1\n')
    P('hdr_nested_brackets', '[[a]]\nx: 1\n')
    P('hdr_unclosed', '[alpha\nx: 1\n')
    P('hdr_closed_early_junk_bracket', '[a]b]\nx: 1\n')
    P('hdr_section_name_include_prefix_indented', '[alpha]\n  [include x.cfg]\ny: 1\n')
    P('hdr_include_word_alone', '[include]\nx: 1\n')
    # error shapes
    P('err_no_section_first_line', 'x: 1\n[alpha]\ny: 2\n')
    P('err_no_section_after_comment', '# c\n\n  \nx: 1\n')
    P('err_no_section_line_four', '\n\n\nx: 1\n')
    P('err_no_section_second_after_blank_hash_cut', 'x#\n[a]\n')
    P('err_no_section_value_only', 'justtext\n')
    P('err_two_bad_lines', '[alpha]\nnovalue\nx: 1\nalsobad\n')
    P('err_three_bad_lines', '[alpha]\nbad1\nbad2\nbad3\n')
    P('err_bad_line_then_continuation_like', '[alpha]\nnovalue\n\tnext\n')
    P('err_empty_name_stores_empty', '[alpha]\n= v\nx: 1\n y\n')
    P('err_empty_name_colon', '[alpha]\n: v\n')
    P('err_empty_name_and_novalue', '[alpha]\n= 1\nbad\n')
    P('err_bad_lines_in_two_sections', '[alpha]\nbad\n[beta]\nworse\n')
    P('err_bad_line_with_hash_cut', '[alpha]\nbad # note\n')
    P('err_bad_line_repr_quotes', '[alpha]\nit\'s bad\n')
    P('err_bad_line_repr_both_quotes', '[alpha]\nit\'s "bad"\n')
    P('err_bad_line_tab', '[alpha]\nbad\tline\n')
    P('err_bad_line_unicode', '[alpha]\nbad é☃\n')
    P('err_bad_line_backslash', '[alpha]\nbad\\line\n')
    P('err_no_section_with_bom', '﻿[alpha]\nx: 1\n')
    # encodings and line endings
    P('enc_crlf', '[alpha]\r\nx: 1\r\ny: 2\r\n')
    P('enc_crlf_continuation', '[alpha]\r\ng:\r\n  one\r\n  two\r\n')
    P('enc_lone_cr', '[alpha]\rx: 1\ry: 2\r')
    P('enc_lone_cr_in_value', '[alpha]\nx: a\rb\n')
    P('enc_mixed_endings', '[alpha]\r\nx: 1\ny: 2\rz: 3\n')
    P('enc_cr_cr_lf', '[alpha]\r\r\nx: 1\n')
    P('enc_bom_first_line', '﻿[alpha]\nx: 1\n')
    P('enc_bom_then_comment', '﻿# c\n[alpha]\nx: 1\n')
    P('enc_nul_in_value', '[alpha]\nx: a\x00b\n')
    P('enc_nul_in_name', '[alpha]\nx\x00y: 1\n')
    P('enc_nul_line', '[alpha]\n\x00\nx: 1\n')
    P('enc_invalid_utf8_main', None, files={MAIN: {'hex': '5b616c7068615d0a783a2066ff0a'}})
    P('enc_invalid_utf8_lone_continuation', None, files={MAIN: {'hex': '5b616c7068615d0a783a2080'}})
    P('enc_valid_utf8_hex', None, files={MAIN: {'hex': '5b616c7068615d0a783a20c3a90a'}})
    P('enc_overlong_utf8', None, files={MAIN: {'hex': '5b616c7068615d0a783a20c0af0a'}})
    P('enc_truncated_utf8', None, files={MAIN: {'hex': '5b616c7068615d0a783a20e2'}})
    P('enc_utf16_bytes', None, files={MAIN: {'hex': 'fffe5b0061005d000a00'}})
    P('missing_main_file', None, files={'/v/other.cfg': '[a]\n'})
    P('main_is_a_directory', None, files={'/v/printer.cfg/': ''})
    P('whitespace_only_lines', '[alpha]\n   \n\t\nx: 1\n')
    P('value_trailing_whitespace', '[alpha]\nx: 1   \t \n')
    P('name_trailing_whitespace', '[alpha]\nx \t: 1\n')
    P('long_value_line', '[alpha]\nx: ' + 'v' * 5000 + '\n')
    P('many_blank_lines_in_value', '[alpha]\ng:\n  a\n' + '\n' * 5 + '  b\n')


def build_include():
    I = lambda cid, text, files=None, main=MAIN: add('include', cid, text, files, main)
    ok = {'/v/a.cfg': '[alpha]\nx: from_a\nonly_a: 1\n', '/v/b.cfg': '[alpha]\nx: from_b\nonly_b: 1\n'}
    I('inc_basic', '[include a.cfg]\n', ok)
    I('inc_order_main_overrides_later', '[include a.cfg]\n[alpha]\nx: main\n', ok)
    I('inc_order_include_overrides_earlier', '[alpha]\nx: main\n[include a.cfg]\n', ok)
    I('inc_two_includes_later_wins', '[include a.cfg]\n[include b.cfg]\n', ok)
    I('inc_two_includes_reversed', '[include b.cfg]\n[include a.cfg]\n', ok)
    I('inc_extra_spaces_after_word', '[include    a.cfg   ]\n', ok)
    I('inc_space_before_word_is_section', '[ include a.cfg]\n[alpha]\ny: 1\n', ok)
    I('inc_word_without_space_is_section', '[includea.cfg]\ny: 1\n', ok)
    I('inc_uppercase_word_is_section', '[Include a.cfg]\ny: 1\n', ok)
    I('inc_header_with_trailing_junk', '[include a.cfg] junk\n', ok)
    I('inc_trailing_comment', '[include a.cfg] # note\n', ok)
    I('inc_commented_out', '# [include a.cfg]\n[alpha]\ny: 1\n', ok)
    I('inc_indented_is_continuation_not_include', '[alpha]\nx: 1\n  [include a.cfg]\ny: 2\n', ok)
    I('inc_indented_first_line', '  [include a.cfg]\n[alpha]\ny: 1\n', ok)
    I('inc_in_continuation_value', '[alpha]\ng:\n  one\n[include a.cfg]\n  two\n', ok)
    I('inc_last_line_no_newline', '[alpha]\ny: 1\n[include a.cfg]', ok)
    I('inc_first_line_no_newline', '[include a.cfg]', ok)
    I('inc_option_after_include_is_no_section_header', '[include a.cfg]\nx: 1\n', ok)
    I('inc_option_after_include_line_counted_from_buffer', '[include a.cfg]\n\n\nx: 1\n', ok)
    I('inc_option_after_include_after_section', '[beta]\nz: 1\n[include a.cfg]\nx: 1\n', ok)
    I('inc_comment_after_include_then_option', '[include a.cfg]\n# c\nx: 1\n', ok)
    I('inc_continuation_after_include', '[alpha]\nz: 1\n[include a.cfg]\n  more\n', ok)
    I('inc_relative_subdir', '[include sub/c.cfg]\n', {'/v/sub/c.cfg': '[alpha]\nx: sub\n'})
    I('inc_relative_in_subdir_of_include', '[include sub/c.cfg]\n',
      {'/v/sub/c.cfg': '[include d.cfg]\n', '/v/sub/d.cfg': '[alpha]\nx: d_in_sub\n'})
    I('inc_dotdot_up', '[include sub/up.cfg]\n',
      {'/v/sub/up.cfg': '[include ../a.cfg]\n', '/v/a.cfg': '[alpha]\nx: up\n'})
    I('inc_dotdot_missing_dir', '[include nodir/../a.cfg]\n', {'/v/a.cfg': '[alpha]\nx: 1\n'})
    I('inc_dotdot_existing_dir', '[include sub/../a.cfg]\n', {'/v/a.cfg': '[alpha]\nx: 1\n', '/v/sub/z.cfg': '[q]\n'})
    I('inc_dot_slash', '[include ./a.cfg]\n', ok)
    I('inc_double_slash', '[include sub//c.cfg]\n', {'/v/sub/c.cfg': '[alpha]\nx: 1\n'})
    I('inc_absolute', '[include /v/a.cfg]\n', ok)
    I('inc_absolute_missing', '[include /v/none.cfg]\n', ok)
    I('inc_glob_star', '[include gamma/*.cfg]\n', {'/v/gamma/1.cfg': '[alpha]\nx: 1\n', '/v/gamma/2.cfg': '[alpha]\nx: 2\ny: 2\n',
                                                  '/v/gamma/skip.txt': 'not config'})
    I('inc_glob_question', '[include gamma/?.cfg]\n', {'/v/gamma/1.cfg': '[alpha]\nx: 1\n', '/v/gamma/22.cfg': '[alpha]\nx: 22\n'})
    I('inc_glob_class', '[include gamma/[ab].cfg]\n', {'/v/gamma/a.cfg': '[alpha]\nx: a\n', '/v/gamma/b.cfg': '[alpha]\nx: b\n',
                                                      '/v/gamma/c.cfg': '[alpha]\nx: c\n'})
    I('inc_glob_negated_class', '[include gamma/[!a].cfg]\n', {'/v/gamma/a.cfg': '[alpha]\nx: a\n', '/v/gamma/b.cfg': '[alpha]\nx: b\n'})
    I('inc_glob_range', '[include gamma/[a-b].cfg]\n', {'/v/gamma/a.cfg': '[alpha]\nx: a\n', '/v/gamma/c.cfg': '[alpha]\nx: c\n'})
    I('inc_glob_unclosed_class_literal', '[include gamma/[a.cfg]\n', {'/v/gamma/[a.cfg': '[alpha]\nx: lit\n'})
    I('inc_glob_empty_result_ok', '[alpha]\nx: 1\n[include none/*.cfg]\n', {})
    I('inc_glob_empty_result_then_option_error', '[include none/*.cfg]\nx: 1\n', {})
    I('inc_glob_hidden_not_matched_by_star', '[include gamma/*]\n', {'/v/gamma/.hid': '[alpha]\nx: hid\n', '/v/gamma/vis.cfg': '[alpha]\ny: 1\n'})
    I('inc_glob_hidden_matched_by_dot_star', '[include gamma/.*]\n', {'/v/gamma/.hid': '[alpha]\nx: hid\n', '/v/gamma/vis.cfg': '[alpha]\ny: 1\n'})
    I('inc_glob_hidden_dot_class_not_matched', '[include gamma/[.]*]\n', {'/v/gamma/.hid': '[alpha]\nx: hid\n'})
    I('inc_glob_hidden_named_directly', '[include gamma/.hid.cfg]\n', {'/v/gamma/.hid.cfg': '[alpha]\nx: hid\n'})
    I('inc_glob_double_star_is_single_level', '[include **/*.cfg]\n', {'/v/d1/x.cfg': '[alpha]\nx: 1\n', '/v/d1/d2/y.cfg': '[alpha]\ny: 1\n'})
    I('inc_glob_magic_in_dir_part', '[include d*/x.cfg]\n', {'/v/d1/x.cfg': '[alpha]\nx: 1\n', '/v/d2/x.cfg': '[alpha]\nx: 2\n', '/v/e/x.cfg': '[alpha]\nx: e\n'})
    I('inc_glob_sorted_dash_before_dot', '[include gamma/*]\n',
      {'/v/gamma/a.cfg': '[alpha]\nx: dot\n', '/v/gamma/a-1.cfg': '[alpha]\nx: dash\n', '/v/gamma/a_1.cfg': '[alpha]\nx: under\n'})
    I('inc_glob_sorted_upper_before_lower', '[include gamma/*.cfg]\n',
      {'/v/gamma/b.cfg': '[alpha]\nx: lower\n', '/v/gamma/B.cfg': '[alpha]\nx: upper\n', '/v/gamma/10.cfg': '[alpha]\nx: ten\n', '/v/gamma/9.cfg': '[alpha]\nx: nine\n'})
    I('inc_glob_matches_directory_fails_open', '[include gamma/*]\n', {'/v/gamma/sub/': '', '/v/gamma/f.cfg': '[alpha]\nx: 1\n'})
    I('inc_directory_named_directly', '[include gamma]\n', {'/v/gamma/': ''})
    I('inc_missing_direct', '[include none.cfg]\n', {})
    I('inc_missing_after_good', '[include a.cfg]\n[include none.cfg]\n', ok)
    I('inc_missing_in_subinclude', '[include a.cfg]\n', {'/v/a.cfg': '[include none.cfg]\n'})
    I('inc_empty_spec', '[include ]\n', {})
    I('inc_empty_spec_spaces', '[include    ]\n[alpha]\nx: 1\n', {})
    I('inc_self', '[include printer.cfg]\n', {})
    I('inc_self_via_dot', '[include ./printer.cfg]\n', {})
    I('inc_mutual', '[include a.cfg]\n', {'/v/a.cfg': '[include b.cfg]\n', '/v/b.cfg': '[include a.cfg]\n'})
    I('inc_mutual_back_to_main', '[include a.cfg]\n', {'/v/a.cfg': '[include printer.cfg]\n'})
    I('inc_diamond_reads_twice_later_wins', '[include a.cfg]\n[include b.cfg]\n',
      {'/v/a.cfg': '[alpha]\nx: a\n[include d.cfg]\n', '/v/b.cfg': '[alpha]\nx: b\n[include d.cfg]\n', '/v/d.cfg': '[alpha]\nd: 1\nx: d\n'})
    I('inc_diamond_files_read_twice', '[include a.cfg]\n[include a.cfg]\n', ok)
    I('inc_glob_matches_visited_ancestor', '[include *.cfg]\n', {'/v/a.cfg': '[alpha]\nx: 1\n'})
    I('inc_depth_17_chain', '[include c1.cfg]\n', dict({'/v/c%d.cfg' % i: '[include c%d.cfg]\n' % (i + 1) for i in range(1, 17)},
                                                       **{'/v/c17.cfg': '[alpha]\nx: leaf\n'}))
    I('inc_depth_4_nested_with_content', '[alpha]\nx: 0\n[include l1.cfg]\n',
      {'/v/l1.cfg': '[alpha]\nx: 1\n[include l2.cfg]\n', '/v/l2.cfg': '[alpha]\nx: 2\n[include l3.cfg]\n', '/v/l3.cfg': '[alpha]\nx: 3\n'})
    I('inc_error_inside_included_file', '[include a.cfg]\n', {'/v/a.cfg': '[alpha]\nbad\nworse\n'})
    I('inc_error_no_header_in_included_file', '[include a.cfg]\n', {'/v/a.cfg': 'x: 1\n'})
    I('inc_error_after_parse_error_walk_continues', '[include a.cfg]\n[include none.cfg]\n', {'/v/a.cfg': '[alpha]\nbad\nworse\n'})
    I('inc_invalid_utf8_included', '[include a.cfg]\n', {'/v/a.cfg': {'hex': '5b616c7068615d0a783a2066ff0a'}})
    I('inc_empty_included_file', '[alpha]\nx: 1\n[include a.cfg]\ny: 1\n', {'/v/a.cfg': ''})
    I('inc_included_crlf', '[include a.cfg]\n', {'/v/a.cfg': '[alpha]\r\nx: crlf\r\n'})
    I('inc_included_continuation_runs_into_main', '[alpha]\ng: one\n[include a.cfg]\n', {'/v/a.cfg': '[alpha]\n  two\n'})
    I('inc_included_default_section', '[include a.cfg]\n[alpha]\nx: 1\n', {'/v/a.cfg': '[DEFAULT]\nd: from_inc\n'})
    I('inc_included_section_split_across_files', '[alpha]\na: 1\n[include a.cfg]\n[alpha]\nz: 9\n', {'/v/a.cfg': '[alpha]\nb: 2\n'})
    I('inc_include_in_comment_tail_of_value', '[alpha]\nx: 1 # [include a.cfg]\n', ok)
    I('inc_include_hash_in_name', '[include a#b.cfg]\n', {'/v/a#b.cfg': '[alpha]\nx: 1\n'})
    I('inc_include_name_with_space', '[include my file.cfg]\n', {'/v/my file.cfg': '[alpha]\nx: sp\n'})
    I('inc_include_unicode_name', '[include café.cfg]\n', {'/v/café.cfg': '[alpha]\nx: u\n'})
    I('inc_include_semicolon_in_spec', '[include a.cfg ;c]\n', ok)
    I('inc_include_header_closed_early', '[include a.cfg] b]\n', ok)
    I('inc_autosave_in_included_file_ignored', '[include a.cfg]\n', {'/v/a.cfg': '[alpha]\nx: 1\n' + block('[beta]\ny = 2')})
    I('inc_main_missing_include_of_main_dir_file', '[include sub/c.cfg]\n', {'/v/sub/c.cfg': '[include ../none.cfg]\n'})
    I('inc_glob_dir_part_magic_empty', '[alpha]\nx: 1\n[include d*/*.cfg]\n', {})
    I('inc_two_bad_lines_in_two_files', '[include a.cfg]\n[include b.cfg]\n', {'/v/a.cfg': '[alpha]\nbad\n', '/v/b.cfg': '[alpha]\nworse\n'})
    I('inc_recursive_three_cycle', '[include a.cfg]\n', {'/v/a.cfg': '[include b.cfg]\n', '/v/b.cfg': '[include c.cfg]\n', '/v/c.cfg': '[include a.cfg]\n'})
    I('inc_main_in_subdir_relative', '[include x.cfg]\n', {'/v/sub/x.cfg': '[alpha]\nx: s\n'}, main='/v/sub/printer.cfg')


def build_autosave():
    A = lambda cid, text, files=None: add('autosave', cid, text, files)
    top = '[alpha]\nx: 1\ny: 2\n'
    A('as_valid_one_section', top + block('[beta]\nz = 3'))
    A('as_valid_two_sections', top + block('[beta]\nz = 3\n\n[gamma]\nw = 4'))
    A('as_valid_overrides_nothing_new_option', top + block('[alpha]\nq = 9'))
    A('as_dup_option_in_top_file_commented', top + block('[alpha]\nx = 9'))
    A('as_dup_option_with_continuation_in_top', '[alpha]\nx:\n  one\n  two\ny: 2\n' + block('[alpha]\nx = 9'))
    A('as_dup_option_case_differs', '[alpha]\nX: 1\n' + block('[alpha]\nx = 9'))
    A('as_dup_option_different_section_not_dup', top + block('[beta]\nx = 9'))
    A('as_dup_default_section_lookup_for_bracket_space', '[DEFAULT]\nx: 1\n[alpha]\ny: 1\n' + block('[ ]\nx = 9'))
    A('as_dup_against_include', '[include a.cfg]\n' + block('[alpha]\nx = 9'), {'/v/a.cfg': '[alpha]\nx: 1\n'})
    A('as_dup_against_include_and_top', '[include a.cfg]\n[alpha]\ny: 1\n' + block('[alpha]\nx = 9\ny = 8'), {'/v/a.cfg': '[alpha]\nx: 1\n'})
    A('as_dup_hyphen_name_cut_at_hyphen', '[alpha]\nmy: 1\n' + block('[alpha]\nmy-opt = 9'))
    A('as_dup_hyphen_name_other_dup', '[alpha]\nmy-opt: 1\n' + block('[alpha]\nmy-opt = 9'))
    A('as_dup_semicolon_anywhere_cut', '[alpha]\nx: 1\n' + block('[alpha]\nx;y = 9'))
    A('as_dup_semicolon_in_value_kept', '[alpha]\nz: 1\n' + block('[alpha]\nq = a;b'))
    A('as_dup_hash_in_value_cut', '[alpha]\nz: 1\n' + block('[alpha]\nq = a#b'))
    A('as_dup_colon_delimiter', '[alpha]\nx: 1\n' + block('[alpha]\nx: 9'))
    A('as_dup_uppercase_in_block', '[alpha]\nx: 1\n' + block('[alpha]\nX = 9'))
    A('as_dup_continuation_lines_in_block', '[alpha]\nx: 1\n' + block('[alpha]\nx =\n  one\n  two\nq = 3'))
    A('as_dup_continuation_after_non_dup', '[alpha]\nz: 1\n' + block('[alpha]\nq =\n  one\n  two'))
    A('as_dup_section_with_spaces_in_header', '[ alpha ]\nx: 1\n' + block('[alpha]\nx = 9'))
    A('as_dup_section_header_space_in_block', '[alpha]\nx: 1\n' + block('[ alpha ]\nx = 9'))
    A('as_dup_block_before_any_section_line_is_blank_section', '[alpha]\nx: 1\n' + block('x = 9'))
    A('as_empty_block', top + block(''))
    A('as_header_only_no_trailing_newline', top.rstrip('\n') + HDR.rstrip('\n'))
    A('as_header_then_blank', top + HDR + '\n')
    A('as_header_on_first_line_is_regular_text', HDR[1:] + '#*# [beta]\n#*# z = 3\n')
    A('as_header_second_line', '\n' + HDR[1:] + '#*# [beta]\n#*# z = 3\n')
    A('as_marker_line_before_header_is_corrupt', top + '#*# stray\n' + block('[beta]\nz = 3'))
    A('as_marker_line_before_header_after_text', '[alpha]\nx: 1\n#*# stray\ny: 2\n' + block('[beta]\nz = 3'))
    A('as_no_header_but_marker_line_is_corrupt', top + '#*# stray\n')
    A('as_no_header_marker_at_file_start_is_not_corrupt', '#*# stray\n' + top)
    A('as_no_header_marker_without_space', top + '#*#x\n')
    A('as_second_header_in_block', top + block('[beta]\nz = 3') + HDR.lstrip('\n'))
    A('as_second_header_right_after_first', top + HDR + HDR.lstrip('\n') + '#*# [beta]\n#*# z = 3\n')
    A('as_line_without_marker_after_block', top + block('[beta]\nz = 3') + 'tail: 1\n')
    A('as_line_without_space_after_marker', top + HDR + '#*#[beta]\n#*# z = 3\n')
    A('as_marker_without_space_inside_block', top + HDR + '#*# [beta]\n#*#z = 3\n')
    A('as_marker_alone_lines_are_fine', top + HDR + '#*# [beta]\n#*#\n#*# z = 3\n')
    A('as_marker_trailing_text_x', top + HDR + '#*# [beta]\n#*#x\n')
    A('as_text_after_block_comment_line', top + block('[beta]\nz = 3') + '# comment\n')
    A('as_blank_lines_after_block_are_stripped', top + block('[beta]\nz = 3') + '\n\n\n')
    A('as_blank_line_inside_block_is_modification', top + HDR + '#*# [beta]\n\n#*# z = 3\n')
    A('as_block_indented_value_lines', top + HDR + '#*# [beta]\n#*#   z = 3\n')
    A('as_block_crlf', (top + block('[beta]\nz = 3')).replace('\n', '\r\n'))
    A('as_block_parse_error_names_top_file', top + HDR + '#*# [beta]\n#*# bad\n#*# worse\n')
    A('as_block_no_section_header_error', top + HDR + '#*# z = 3\n')
    A('as_block_error_with_regular_include', '[include a.cfg]\n' + HDR + '#*# z = 3\n', {'/v/a.cfg': '[alpha]\nx: 1\n'})
    A('as_block_default_section', top + block('[DEFAULT]\nd = 1\n\n[beta]\nz = 3'))
    A('as_block_section_matches_regular_merges', top + block('[alpha]\nnew = 1\n\n[alpha]\nnew2 = 2'))
    A('as_block_same_section_as_regular_adds_options', '[alpha]\nx: 1\n' + block('[alpha]\nq = 5'))
    A('as_block_section_order_after_regular', '[b]\n1: 1\n' + block('[a]\n2 = 2'))
    A('as_block_comment_char_hash_in_value', top + block('[beta]\nz = 3 # c'))
    A('as_block_semicolon_after_space', top + block('[beta]\nz = 3 ;c'))
    A('as_block_empty_value', top + block('[beta]\nz ='))
    A('as_block_unicode', top + block('[beta]\nz = café'))
    A('as_header_text_in_a_value_line', '[alpha]\nx: 1\n' + HDR.replace('\n', '\n  ', 1))
    A('as_header_inside_comment_not_a_header', '# ' + HDR.strip('\n').split('\n')[0] + '\n' + top)
    A('as_header_partial_only_first_line', top + '\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# [beta]\n#*# z = 3\n')
    A('as_header_variant_trailing_space', top + HDR.replace('>\n', '> \n', 1) + '#*# [beta]\n#*# z = 3\n')
    A('as_block_then_regular_include_in_regular_part', '[include a.cfg]\n' + block('[beta]\nz = 3'), {'/v/a.cfg': '[beta]\nk: 1\n'})
    A('as_dup_all_options_of_section_commented', '[alpha]\nx: 1\ny: 2\n' + block('[alpha]\nx = 8\ny = 9'))
    A('as_dup_option_in_continuation_not_checked', '[alpha]\ng:\n  x: 1\n' + block('[alpha]\nx = 8'))
    A('as_dup_comment_only_regular_not_dup', '[alpha]\n# x: 1\n' + block('[alpha]\nx = 8'))
    A('as_dup_option_uppercase_in_top_not_in_include', '[alpha]\nXY: 1\n' + block('[alpha]\nxy = 8\nzz = 7'))
    A('as_dup_value_has_semicolon_top', '[alpha]\nx: 1;2\n' + block('[alpha]\nx = 8'))


def build_all():
    for g in GROUPS:
        CASES[g] = []
    build_parser()
    build_include()
    build_autosave()
    out = {}
    seen = set()
    for g in GROUPS:
        lines = []
        for c in CASES[g]:
            if c['id'] in seen:
                raise SystemExit('duplicate case id ' + c['id'])
            seen.add(c['id'])
            case = {'id': c['id'], 'files': c['files'], 'main': c['main'], 'expect': oracle_reader.run_case(c)}
            lines.append(common.canon(case) + '\n')
        out[g] = ''.join(lines).encode('ascii')
    return out


def manifest_text(data):
    lines = ['# python ' + common.PYVER + '\n']
    for g in GROUPS:
        lines.append('%s  vectors/reader/%s.jsonl\n' % (hashlib.sha256(data[g]).hexdigest(), g))
    return ''.join(lines)


def disk_path(g):
    return os.path.join(OUT, 'reader', g + '.jsonl')


def manifest_version():
    try:
        with open(MANIFEST, encoding='utf-8') as f:
            first = f.readline().strip()
    except OSError:
        return None
    return first[len('# python '):] if first.startswith('# python ') else None


def cmd_update():
    if platform.python_version() != common.PYVER:
        sys.exit('python %s != %s' % (platform.python_version(), common.PYVER))
    data = build_all()
    os.makedirs(os.path.join(OUT, 'reader'), exist_ok=True)
    for g in GROUPS:
        with open(disk_path(g), 'wb') as f:
            f.write(data[g])
    with open(MANIFEST, 'w', encoding='utf-8') as f:
        f.write(manifest_text(data))
    print('updated: %d cases' % sum(len(CASES[g]) for g in GROUPS))


def cmd_check():
    found = platform.python_version()
    mv = manifest_version()
    if mv != found:
        sys.exit('python %s != %s' % (found, mv))
    data = build_all()
    bad = []
    for g in GROUPS:
        try:
            with open(disk_path(g), 'rb') as f:
                if f.read() != data[g]:
                    bad.append(g)
        except OSError:
            bad.append(g)
    try:
        with open(MANIFEST, encoding='utf-8') as f:
            if f.read() != manifest_text(data):
                bad.append('vectors.sha256')
    except OSError:
        bad.append('vectors.sha256')
    if bad:
        sys.exit('differs from disk: ' + ', '.join(bad))
    print('ok: %d cases' % sum(len(CASES[g]) for g in GROUPS))


def cmd_interp_diff():
    """Design G2 check against a second CPython: ids whose result differs from the disk vectors (exit 0 either way)."""
    print('python %s (manifest %s)' % (platform.python_version(), manifest_version()))
    data = build_all()
    diff = []
    for g in GROUPS:
        with open(disk_path(g), 'rb') as f:
            old = [json.loads(l) for l in f.read().decode('ascii').splitlines()]
        new = [json.loads(l) for l in data[g].decode('ascii').splitlines()]
        olds = {c['id']: c for c in old}
        for c in new:
            if c['id'] not in olds or olds[c['id']]['expect'] != c['expect']:
                diff.append(c['id'])
    print('differing: %d' % len(diff))
    for i in diff:
        print('  ' + i)


CATALOGUE = ['Unable to open config file', "Include file '", 'Recursive include of config file',
             'Source contains parsing errors', 'File contains no section headers']


def cmd_catalogue():
    counts = {k: 0 for k in CATALOGUE}
    multi = 0
    for g in GROUPS:
        with open(disk_path(g), encoding='ascii') as f:
            for line in f:
                e = json.loads(line)['expect']['error']
                if not e:
                    continue
                for k in CATALOGUE:
                    if k in e['text']:
                        counts[k] += 1
                if 'Source contains parsing errors' in e['text'] and e['text'].count('\n\t[line') >= 2:
                    multi += 1
    for k in CATALOGUE:
        print('%4d  %s' % (counts[k], k))
    print('%4d  parsing errors with at least two bad lines' % multi)
    low = [k for k in CATALOGUE if counts[k] < 3] + (['multi-line parsing errors'] if multi < 3 else [])
    if low:
        sys.exit('below 3: ' + ', '.join(low))


if __name__ == '__main__':
    modes = {'--update': cmd_update, '--check': cmd_check, '--catalogue': cmd_catalogue, '--interp-diff': cmd_interp_diff}
    if len(sys.argv) != 2 or sys.argv[1] not in modes:
        sys.exit('usage: gen_reader_vectors.py --update | --check | --catalogue | --interp-diff')
    modes[sys.argv[1]]()
