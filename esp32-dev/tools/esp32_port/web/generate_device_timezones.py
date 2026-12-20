#!/usr/bin/env python3
"""Freeze minute offsets for the pinned SDK's supported epoch range.
Run on a host with reviewed IANA zoneinfo; update only as a reviewed source change.
"""
from datetime import datetime, timezone
from pathlib import Path
from zoneinfo import ZoneInfo
import sys
ZONES=('UTC','America/Los_Angeles','America/Denver','America/Chicago','America/New_York','Europe/London','Europe/Paris','Asia/Tokyo','Australia/Sydney')
START, END=1735689600,2145916800

def offset(z,t):
    seconds=int(datetime.fromtimestamp(t,timezone.utc).astimezone(z).utcoffset().total_seconds())
    assert seconds%60==0
    return seconds//60

def transitions(name):
    z=ZoneInfo(name); prev=START; old=offset(z,prev); rows=[(prev,old)]
    for t in range(START+3600,END,3600):
        new=offset(z,t)
        if new!=old:
            lo,hi=prev,t
            while hi-lo>1:
                mid=(lo+hi)//2
                if offset(z,mid)==old:lo=mid
                else:hi=mid
            rows.append((hi,new));old=new
        prev=t
    return rows

def generate():
    s=['#pragma once','// Generated from host IANA zoneinfo; valid only for the pinned SDK epoch window.','#include "HmiClockText.h"','#include "DisplayPreferenceJournal.h"','namespace gaggia::target {','struct ZoneTransition {int64_t utc;int minutes;};']
    for i,name in enumerate(ZONES):
        s.append('inline constexpr ZoneTransition zone'+str(i)+'[]={'+','.join('{%d,%d}'%r for r in transitions(name))+'}; // '+name)
    s+=['struct ZoneTable {const ZoneTransition* rows;size_t count;};','inline constexpr ZoneTable deviceZones[]={'+','.join('{zone%d,sizeof zone%d/sizeof *zone%d}'%(i,i,i) for i in range(len(ZONES)))+'};','inline bool deviceOffset(uint32_t zone,int64_t utc,int& offset){','    if(zone>=sizeof deviceZones/sizeof *deviceZones||!webbench::NetworkClock::plausible(utc))return false;','    auto table=deviceZones[zone];size_t lo=0,hi=table.count;','    while(hi-lo>1){size_t mid=lo+(hi-lo)/2;if(table.rows[mid].utc<=utc)lo=mid;else hi=mid;}','    offset=table.rows[lo].minutes;return true;','}','inline std::array<char,10> deviceClockText(webbench::ClockReading reading,DisplayPrefsValues prefs){','    int offset=0;if(!DisplayPreferenceJournal::valid(prefs)||!deviceOffset(prefs.zone,reading.utc,offset))return {};','    return hmiClockText(reading,offset,prefs.hour12==1);','}','}']
    return '\n'.join(s)+'\n'
if __name__=='__main__':
    path=Path(__file__).resolve().parent.parent/'target/DeviceTimeZone.h'; text=generate()
    if '--check' in sys.argv: assert path.read_text()==text
    else:path.write_text(text)
