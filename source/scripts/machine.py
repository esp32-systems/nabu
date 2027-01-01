#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the NABU in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

import re
from control import *

NAME = "the NABU"
GREETING = "NABUCONTROL"
ROMS = "nabu"
HAS = "try sound regs load type menu"
FRAME_RATE = 59.92
PARTS = [("Z80","the Z80"),("Others","the picture, sound, keyboard and network link")]
REGISTERS = ["AF","BC","DE","HL","IX","IY","SP","PC","AF'","BC'","DE'","HL'","I","R","IM","IFF"]
FLAGS = ("AF","SZ5H3PNC")
START_DIRECTORY = "/software/nabu"
LOAD_AT = None
TYPING = None
TYPE_AT_ONCE = 40

CHARACTER_KEYS = { "go":0x0D,"del":0x7F,"esc":0x1B,"tab":0x09 }
SPECIAL_KEYS = {                                                                # TYPE's bytes : pressed, then + 10h released
    "right":0xE0,"left":0xE1,"up":0xE2,"down":0xE3,"next":0xE4,"prev":0xE5,
    "no":0xE6,"yes":0xE7,"sym":0xE8,"pause":0xE9,"tv":0xEA
}
def TypeBytes(text):
    out = bytearray()
    for part in re.split(r"(\{[a-z]+\})",text.replace("\\n","\n")):
        key = part[1:-1]
        if part.startswith("{") and key in SPECIAL_KEYS: out += bytes([SPECIAL_KEYS[key],SPECIAL_KEYS[key] + 0x10])
        elif part.startswith("{") and key in CHARACTER_KEYS: out.append(CHARACTER_KEYS[key])
        else:
            for c in part:
                if c != "\n" and not 0x20 <= ord(c) < 0x7F: raise ControlError("Can't type {0!r}".format(c))
                out.append(0x0D if c == "\n" else ord(c))
    return bytes(out)

@Command("start <file>","run a program that is on the storage","media",(1,1))
def Start(link,storage,words,args):
    link.Command("LOAD",Name(words[0]),timeout = 60)

@Command("channel [name]","show or change the channel, and reset : \"cycle 2 raw\", a program such as WEATHER.NABU, or - for none","media",words = (0,9))
def ChannelCommand(link,storage,words,args):
    name = link.Command("CHANNEL",*([Name(" ".join(words))] if words else []))
    print("Channel : {0}".format(bytes.fromhex(name).decode("latin-1") or "none"))
