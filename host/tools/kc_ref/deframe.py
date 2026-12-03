# SPDX-License-Identifier: GPL-3.0-only
# Raw .serial de-framer: the splitter loop of stage2-groundwork/evidence/s2d/exp/rawcheck.py (lines 6-26) over
# MessageParser.check_packet, made strict (contract 1.2). It splits a recorded host-to-MCU byte stream into message blocks and each block
# into commands. Unlike rawcheck.py it never resyncs: a bad block or a leftover byte means the recording is not a clean stream.
#
#   cmds, blocks = deframe(data, parser)
#       parser   a msgproto.MessageParser that has processed the dictionary of the MCU the stream was sent to
#       cmds[i]  {"raw": <hex of the command's bytes in the block>, "name": <command name>, "params": <decoded params dict>}
#       blocks   number of blocks
#   DeframeError: a negative check_packet result (bad length, sequence, sync or CRC), a block cut short, trailing bytes that do not make a
#   block, an unknown command id, or a command that overruns its block.
# The CLI (--serial --dict --out --as-m --first-c) is added by Task P0.3.
import msgproto


class DeframeError(Exception):
    pass


def deframe(data, parser):
    buf = bytearray(data)
    off = 0  # offset of buf[0] in data, for messages
    cmds = []
    blocks = 0
    while buf:
        n = parser.check_packet(buf)
        if n == 0:
            raise DeframeError('%d leftover byte(s) at offset %d do not make a block' % (len(buf), off))
        if n < 0:
            raise DeframeError('bad block at offset %d (length, sequence, sync or CRC)' % off)
        block = buf[:n]
        del buf[:n]
        blocks += 1
        pos = msgproto.MESSAGE_HEADER_SIZE
        end = n - msgproto.MESSAGE_TRAILER_SIZE
        while pos < end:
            try:
                msgid, _ = parser.msgid_parser.parse(block, pos)
                fmt = parser.messages_by_id.get(msgid)
                if fmt is None:
                    raise DeframeError('unknown command id %d in the block at offset %d' % (msgid, off))
                params, npos = fmt.parse(block, pos)
            except IndexError:
                raise DeframeError('command cut short in the block at offset %d' % off)
            if npos > end:
                raise DeframeError('command %s overruns the block at offset %d' % (fmt.name, off))
            cmds.append({'raw': bytes(block[pos:npos]).hex(), 'name': fmt.name, 'params': params})
            pos = npos
        off += n
    return cmds, blocks
