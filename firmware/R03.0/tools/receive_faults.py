#!/usr/bin/env python3
"""Trusted LAN UDP receiver for an explicitly configured Linux host; not ESP32-C5 firmware."""
import argparse, socket, re, time, pathlib
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--bind',required=True,help='Local trusted-LAN interface address, not 0.0.0.0')
p.add_argument('--port',type=int,default=5514)
p.add_argument('--output',type=pathlib.Path,default=pathlib.Path('nh-faults.log'))
p.add_argument('--max-bytes',type=int,default=262144)
a=p.parse_args()
if a.bind=='0.0.0.0': p.error('Choose the specific trusted LAN IP')
if not 4096<=a.max_bytes<=16*1024*1024:p.error('Invalid log bound')
pattern=re.compile(rb'NH\|\d{1,10}\|\d{1,10}\|\d{1,5}\|\d{1,5}\|\d{1,10}')
with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
    s.bind((a.bind,a.port))
    while True:
        data,peer=s.recvfrom(128)
        if not pattern.fullmatch(data): continue
        line=f'{time.time():.3f} {peer[0]} '.encode()+data+b'\n'
        if a.output.exists() and a.output.stat().st_size+len(line)>a.max_bytes:
            a.output.replace(a.output.with_suffix(a.output.suffix+'.old'))
        with a.output.open('ab') as f: f.write(line)
