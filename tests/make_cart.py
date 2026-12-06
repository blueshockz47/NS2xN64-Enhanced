#!/usr/bin/env python3
"""Generate a small original diagnostic cartridge: VI color bars and AI tone.
It contains no Nintendo IPL, no copied games, and no commercial data.
"""
import struct,sys
rom=bytearray(1024*1024)
rom[0:4]=bytes.fromhex("80371240")
struct.pack_into(">III",rom,4,0xf,0x80000400,0x1444)
rom[0x20:0x34]=b"NS64 ORIGINAL TEST  "
rom[0x3b:0x40]=b"NNTE\x00"
code=[]
def i(op,s,t,a): code.append((op<<26)|(s<<21)|(t<<16)|(a&0xffff))
def r(s,t,d,fun): code.append((s<<21)|(t<<16)|(d<<11)|fun)
def li(t,v):
    i(15,0,t,v>>16)
    i(13,t,t,v)
def reg(base,off,v):
    li(10,v)
    i(43,base,10,off)
def loop(s,t,target,op=5):
    i(op,s,t,target-len(code)-1)
    code.append(0)
# Raster stripes in RDRAM, uncached address.
li(8,0xa0100000)
for rgb in (0x6622ffff,0x25cfbfff,0xfed884ff):
    li(9,rgb);i(9,8,11,0) # compute end with 32-bit offset
    li(12,320*80*4)
    r(11,12,11,33)
    at=len(code)
    i(43,8,9,0);i(9,8,8,4);loop(8,11,at)
# 2048 stereo samples alternating polarity, peak ~12%.
li(8,0xa0180000);li(11,0xa0182000);li(9,0x0fff0fff);li(12,0xf000f000)
at=len(code);i(43,8,9,0);i(43,8,12,4);i(9,8,8,8);loop(8,11,at)
li(8,0xa4400000)
for off,value in [(0,0x320f),(4,0x100000),(8,320),(12,2),(0x14,0x03e52239),
                  (0x18,525),(0x1c,0x0c15),(0x20,0x0c150c15),(0x24,0x006c02ec),
                  (0x28,0x002501ff),(0x2c,0x000e0204),(0x30,0x200),(0x34,0x400)]:
    reg(8,off,value)
li(8,0xa4500000)
for off,value in [(8,1),(0x10,1103),(0x14,15),(0,0x180000),(4,8192)]:reg(8,off,value)
at=len(code);i(35,8,13,12);i(12,13,13,1);loop(13,0,at)
reg(8,0,0x180000);reg(8,4,8192);loop(0,0,at,4)
for idx,v in enumerate(code):struct.pack_into(">I",rom,0x40+4*idx,v)
with open(sys.argv[1],"wb") as f:f.write(rom)
