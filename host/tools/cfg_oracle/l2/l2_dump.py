# SPDX-License-Identifier: GPL-3.0-only
# Klipper extras module for the L2 spike: when the printer reaches `ready`, write printer.configfile.settings and the
# raw config as JSON to $L2_OUT (default l2-settings.json) and say so on stdout. Loaded by an extra `[l2_dump]` section
# that run_l2.sh appends to a COPY of the chain's printer.cfg (the chain itself is never touched).
import json, os


class L2Dump:
    def __init__(self, config):
        self.printer = config.get_printer()
        self.printer.register_event_handler('klippy:ready', self.handle_ready)

    def handle_ready(self):
        cfg = self.printer.lookup_object('configfile')
        status = cfg.get_status(0.)
        out = {'settings': status.get('settings'), 'config': status.get('config'),
               'save_config_pending': status.get('save_config_pending')}
        path = os.environ.get('L2_OUT', 'l2-settings.json')
        with open(path, 'w') as f:
            json.dump(out, f, sort_keys=False)
        print('l2_dump: ready reached, %d settings sections written to %s' % (len(out['settings'] or {}), path))


def load_config(config):
    return L2Dump(config)
