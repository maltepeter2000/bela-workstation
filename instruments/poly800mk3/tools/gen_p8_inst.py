#!/usr/bin/env python3
"""Generates pd/poly800.i~.pd: poly800~ as one instrument object (common/tools/instobj.py), with
the editor p8edit, the controller layer p8cc, the pads p8pads with the pad translator p8nav and
lkdisplay. Notes come from [notein] (poly800~ has no raw MIDI inlet), the channel is ch1. The
user bank p8user-bank.txt is kept by the editor and p8nav: inside poly800.i~ both use the file
beside the patch (else, as before, the one beside poly800~ or the factory programs).

    [poly800.i~ <channel> <pads channel>] -> [dac~]

Run after the abstractions are generated (make gen does).
usage: python3 tools/gen_p8_inst.py
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PD = os.path.join(os.path.dirname(HERE), "pd")
sys.path.insert(1, os.path.join(HERE, "..", "..", "..", "common", "tools"))
import instobj                                   # noqa: E402

if __name__ == "__main__":
    instobj.write(os.path.join(PD, "poly800.i~.pd"),
                  obj="poly800.i~", ext="poly800~", short="poly800",
                  edit=os.path.join(PD, "p8edit.pd"), edit_title="poly800~ editor",
                  cc=os.path.join(PD, "p8cc.pd"),
                  pads=os.path.join(PD, "p8pads.pd"), nav=os.path.join(PD, "p8nav.pd"),
                  lkdisplay=os.path.join(PD, "lkdisplay.pd"),
                  banks=[], editor_bank="p8user-bank.txt",
                  midi=("notein",), channel_msg="ch1", clock=True)
