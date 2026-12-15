"""Offline P29 menu and fault timeline. Outputs only allowlisted counters.
Example: python CheckSessionLog.py HitmanCoop.log --at 2026-01-02T20:01:07
Use the local fault second from Windows. File copy times are unreliable.
"""
import argparse
from collections import Counter
from datetime import datetime
import json
import re
from pathlib import Path

ROW = re.compile(r'^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3})\s+\+\d+\.\d+\s+\w+\s+(start|hub|follow|link|stats|check|perf)\s+\| (.*)$')
ACTIONS = {0:'host', 4:'copy', 5:'status', 6:'session', 8:'mission', 9:'settings', 10:'controls',
           12:'ready', 13:'countdown', 14:'invite', 17:'option', 22:'join', 23:'lan'}
OPTIONS = {1:'follow', 2:'wait', 4:'hud', 5:'radar', 6:'stream', 7:'auto'}
PAGES = {0:'main', 2:'pause'}
LINK = re.compile(r'ping=(\d+)ms loss=(\d+(?:\.\d+)?)% jitter=(\d+)ms pending=(\d+) localDrops=(\d+) avatarAge=(-?\d+)ms')
STATS = re.compile(r'ping (\d+) ms, loss (\d+(?:\.\d+)?)%, jitter (\d+) ms, .*? (\d+) unacked, .*? (\d+) dropped, (\d+) came late')
CHECK = re.compile(r'sync check: (\d+) NPCs in both games: (\d+) in the same place, (\d+) 1-5 m apart, (\d+) over 5 m;')
PINS = re.compile(r'pins: (\d+) NPCs, (\d+) poses put right .*?, (\d+) already right, (\d+) unusable(?:, (\d+) distant verified by local root)?')


def timeline(lines, fault, seconds=30):
    """Treat the entire fault second as uncertain. Never mix it into pre-fault statistics."""
    fault = fault.replace(microsecond=0)
    if fault.tzinfo is not None or not 1 <= seconds <= 600:
        raise ValueError('Use a local timestamp and a window from 1 to 600 seconds.')
    result = {k: [] for k in ('before', 'fault_second', 'after')}
    menu = Counter()
    fix = None
    for line in lines:
        if len(line)>8192:
            continue
        row = ROW.match(line)
        if not row:
            continue
        date, channel, body = row.groups()
        try:
            t = datetime.fromisoformat(date)
        except ValueError:
            continue
        delta = round((t-fault).total_seconds()*1000)
        if channel=='start':
            version = re.search(r'build for game [\d.]+ / Fix (\d{1,4})\b', body)
            if version and delta < 1000:
                fix = int(version[1])
                menu.clear()
                for samples in result.values():
                    samples.clear()
            elif version:
                break
        if channel=='hub' and delta < 0:
            action = re.fullmatch(r'accepted menu action=(\d+) page=(\d+)',body)
            if action and int(action[1]) in ACTIONS and int(action[2]) in PAGES:
                menu[PAGES[int(action[2])] + '.' + ACTIONS[int(action[1])]] += 1
            saved = re.fullmatch(r'saved option=(\d+) value=([01]) page=([02])',body)
            if saved and int(saved[1]) in OPTIONS:
                menu[PAGES[int(saved[3])] + '.saved.' + OPTIONS[int(saved[1])]] += 1
            if re.fullmatch(r'controller event=\d+ page=0 fields=0 type=void',body):
                menu['main.idle_logged'] += 1
            continue
        if channel=='follow' and delta < 0:
            for marker, key in [('waiting for live menu, epoch=', 'waiting'),
                                ('submitting local start-contract action', 'submitted'),
                                ('no mission load observed, epoch=', 'expired')]:
                if body.startswith(marker):
                    menu['follow.' + key] += 1
        if not -seconds*1000 <= delta < (seconds+1)*1000:
            continue
        sample = {}
        if channel in ('stats','link'):
            m = LINK.fullmatch(body) if channel=='link' else STATS.search(body)
            if m:
                a,b,c,d,e,f=m.groups()
                sample.update(ping_ms=int(a),estimated_loss_pct=float(b),jitter_ms=int(c),
                              outstanding=int(d),local_drop_counter=int(e))
                if channel=='stats':
                    sample['late_counter']=int(f)
                elif int(f)>=0:
                    sample['avatar_age_ms']=int(f)
            if channel=='stats' and (m := re.search(r'puppet drift avg [\d.]+ m, max (\d+(?:\.\d+)?) m', body)):
                sample['local_readback_max_m']=float(m[1])
        elif channel=='check' and (m := CHECK.match(body)):
            sample.update(compared=int(m[1]),near=int(m[2]),moderate=int(m[3]),
                          over_5m=int(m[4]),partial='part of the check was lost' in body)
            distances = re.findall(r'\b[0-9a-fA-F]{16} (\d+(?:\.\d+)?) m \(',body.partition('Worst: ')[2])
            if distances:
                sample['cross_peer_max_m']=max(map(float,distances))
        elif channel=='perf' and (m := PINS.search(body)):
            sample.update(pinned=int(m[1]),corrected=int(m[2]),aligned=int(m[3]),unusable=int(m[4]))
            if m[5] is not None:
                sample['distant']=int(m[5])
        if sample:
            bucket='before' if delta<0 else 'fault_second' if delta<1000 else 'after'
            result[bucket].append(dict(sample,ms_from_fault_second=delta,kind=channel))
    if not any(result.values()) and not menu:
        raise ValueError('No matching samples. Check local time, build and log rotation.')
    return dict(fix=fix,menu_before=dict(menu),window_seconds=seconds,**result)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log',type=Path)
    parser.add_argument('--at',required=True,help='Local fault second YYYY-MM-DDTHH:MM:SS')
    parser.add_argument('--seconds',type=int,default=30)
    args=parser.parse_args()
    try:
        with args.log.open('r',encoding='utf-8-sig',errors='replace') as source:
            data=timeline(source,datetime.fromisoformat(args.at),args.seconds)
        print(json.dumps(data,indent=2,allow_nan=False))
    except (OSError,ValueError,OverflowError):
        parser.error('Unable to build timeline. Check input log, local time and window.')


if __name__=='__main__':
    main()
