# usage: split.py KLIPPYDIR DICT out.serial  -> json lines {i, name, raw(hex), text}; class derived like spec 5.1 (first N_C=45 -> C)
import sys, json, collections
sys.path.insert(0, sys.argv[1])
import msgproto
mp = msgproto.MessageParser()
mp.process_identify(open(sys.argv[2], 'rb').read(), decompress=False)
data = bytearray(open(sys.argv[3], 'rb').read())
out = []; blocks = 0
while data:
    l = mp.check_packet(data)
    if l == 0: break
    if l < 0: data = data[-l:]; continue
    s = data[:l]; data = data[l:]; blocks += 1
    pos = msgproto.MESSAGE_HEADER_SIZE
    while pos < len(s) - msgproto.MESSAGE_TRAILER_SIZE:
        msgid, _ = mp.msgid_parser.parse(s, pos)
        mid = mp.messages_by_id[msgid]
        params, npos = mid.parse(s, pos)
        out.append({'name': mid.name, 'raw': bytes(s[pos:npos]).hex(), 'text': mid.format_params(params), 'params': params, 'seq': s[1] & 15})
        pos = npos
print(json.dumps({'blocks': blocks, 'n': len(out), 'leftover': len(data)}), file=sys.stderr)
for i, o in enumerate(out):
    o['i'] = i; print(json.dumps(o))
