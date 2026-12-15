"""Optional independent BLE observer, using the previously validated service data.
Run outside NEXUS in a Bleak environment. Explicitly enroll one local peer.
The peer address is local configuration, not published, and is not authentication.
"""
import argparse
import asyncio
import json
import sqlite3
import struct
import time
import uuid
from pathlib import Path

SERVICE_UUID="5c4e2101-7ac0-4b9a-8a13-d652731c9001"


def decode(payload,rssi):
    if len(payload)!=8:
        return None
    schema,flags,sequence,uptime=struct.unpack("<BBHI",payload)
    if schema!=1:
        return None
    return {"transport":"ble","schema":schema,"flags":flags,"device_sequence":sequence,
            "device_uptime_s":uptime,"rssi_dbm":rssi}


async def collect(peer,path,duration):
    from bleak import BleakScanner
    queue=asyncio.Queue(maxsize=64)
    boot="ble:"+uuid.uuid4().hex
    last=None
    seq=0
    loop=asyncio.get_running_loop()
    def enqueue(payload,rssi):
        nonlocal last
        sample=decode(payload,rssi)
        if sample is None or payload==last:
            return
        if queue.full():
            return  # bounded, do not claim complete reception
        last=payload
        queue.put_nowait((time.time(),sample))
    def receive(device,adv):
        if device.address.lower()!=peer.lower():
            return
        for key,payload in adv.service_data.items():
            if key.lower()==SERVICE_UUID:
                loop.call_soon_threadsafe(enqueue,bytes(payload),adv.rssi)
    Path(path).parent.mkdir(parents=True,exist_ok=True)
    db=sqlite3.connect(path)
    try:
        db.execute("PRAGMA journal_mode=WAL")
        db.execute("CREATE TABLE IF NOT EXISTS telemetry (boot TEXT,seq INTEGER,received REAL,sample TEXT,PRIMARY KEY(boot,seq))")
        db.commit()
        deadline=time.monotonic()+duration if duration else None
        async with BleakScanner(detection_callback=receive):
            while deadline is None or time.monotonic()<deadline:
                try:
                    at,sample=await asyncio.wait_for(queue.get(),timeout=1)
                except asyncio.TimeoutError:
                    continue
                seq+=1
                db.execute("INSERT INTO telemetry VALUES(?,?,?,?)",(boot,seq,at,json.dumps(sample)))
                db.execute("DELETE FROM telemetry WHERE received<?",(time.time()-7*86400,))
                db.commit()
                print(json.dumps(sample),flush=True)
    finally:
        db.close()


def main():
    p=argparse.ArgumentParser()
    p.add_argument("--peer",required=True,help="local OS BLE peripheral ID; verify against owned C5")
    p.add_argument("--db",required=True)
    p.add_argument("--duration",type=int,default=0,help="seconds; 0 runs until interrupted")
    a=p.parse_args()
    if a.duration<0:
        p.error("duration must be nonnegative")
    asyncio.run(collect(a.peer,a.db,a.duration))


if __name__=="__main__":
    main()
