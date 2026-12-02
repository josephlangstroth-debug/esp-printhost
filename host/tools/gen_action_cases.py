#!/usr/bin/env python
# SPDX-License-Identifier: GPL-3.0-only
# Writes host/test/action_cases.jsonl: one JSON line [template, ok, output, actions] per template below, each computed by the
# oracle (Klipper's own Jinja2 2.11.3 and PrinterGCodeMacro's action_* signatures). `ratos_diff --check-cases` replays them against
# kjinja's model of the action functions (ctest: ratos_diff_actions). Nothing here is typed in from memory.
#   host/tools/ratos_oracle/.venv/bin/python host/tools/gen_action_cases.py
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'ratos_oracle'))
sys.argv = ['x']
import oracle

T = []
for fn, arg in (('action_respond_info', 'msg'), ('action_raise_error', 'msg'), ('action_emergency_stop', 'msg')):
    T += ['{%s("m")}' % fn, '{%s(%s="m")}' % (fn, arg), '{%s(%s="x=%%s" %% printer.toolhead.position.x)}' % (fn, arg),
          '{%s("a", "b")}' % fn, '{%s(%s="a", prefix="b")}' % (fn, arg), '{%s("a", %s="b")}' % (fn, arg), '{%s(nosuch=1)}' % fn,
          ]
    if fn != 'action_respond_info':   # (the oracle records a non-str respond_info message as it is, where Klipper's would fail on .strip())
        T += ['{%s(%s=5)}' % (fn, arg), '{%s(%s=none)}' % (fn, arg), '{%s(%s=[1, "a"])}' % (fn, arg)]
T += ['{action_respond_info()}', '{action_raise_error()}', '{action_emergency_stop()}', '{action_emergency_stop(5)}', '{action_emergency_stop(1.5)}',
      '{action_emergency_stop(none)}', '{action_emergency_stop(true)}', '{action_emergency_stop([1])}', '{action_emergency_stop({"a": 1})}',
      '{action_emergency_stop("halt")}', '{action_raise_error(5)}', '{action_raise_error(1.5)}', '{action_raise_error([1, "a"])}',
      '{action_call_remote_method("m")}', '{action_call_remote_method(method="m")}', '{action_call_remote_method("m", a=1, b="x")}',
      '{action_call_remote_method(method="m", a=1)}', '{action_call_remote_method("m", method="x")}', '{action_call_remote_method()}',
      '{action_call_remote_method("a", "b")}', '{action_call_remote_method(a=1)}', '{action_call_remote_method("m", method="x", a=1)}',
      '{action_call_remote_method(5)}', '{action_call_remote_method("m", a=[1, 2], b={"k": none})}',
      'a{action_respond_info("x")}b{action_respond_info(msg="y")}c']

w = oracle.World()
rows = []
for t in T:
    out, err, act = w.eval_template(t, 'ready', {}, None)
    rows.append([t, err is None, out if err is None else '', act])
path = os.path.join(HERE, '..', 'test', 'action_cases.jsonl')
with open(path, 'w', encoding='utf-8', newline='\n') as f:
    for r in rows: f.write(json.dumps(r, ensure_ascii=True) + '\n')
print('%d action cases (%d render, %d raise)' % (len(rows), sum(1 for r in rows if r[1]), sum(1 for r in rows if not r[1])))
