#!/usr/bin/env python3
"""Validate the *non-authorizing* bench qualification ledger. No device access."""
import argparse,copy,json,pathlib
REQUIRED={"P01":[],"P02":["P01"],"P03":["P01","P02"],"P04":["P01","P02"],"P05":["P01","P02"],"P06":["P03","P04","P05"],"P07":["P06"],"P08":["P07"]}
def check(x):
    if x.get("schema")!=1 or x.get("candidate")!="WP60 RC8.1" or x.get("machine_firmware") is not False or x.get("physical_authority") is not False or x.get("physical_qualification")!="NOT PERFORMED":raise ValueError("Invalid isolation classification")
    stages=x.get("stages",[])
    if len(stages)!=len(REQUIRED) or [s.get("id") for s in stages]!=list(REQUIRED):raise ValueError("Missing or duplicate qualification stage")
    for s in stages:
        if s.get("depends_on")!=REQUIRED[s["id"]] or s.get("status")!="NOT_RUN" or s.get("evidence")!=[] or not s.get("required_evidence"):raise ValueError("Bench package cannot claim physical evidence")
    return {"physical_qualification":"NOT PERFORMED","physical_authority":False,"open_stages":len(stages)}
def main():
    p=argparse.ArgumentParser();p.add_argument("--ledger",type=pathlib.Path,required=True);a=p.parse_args();x=json.loads(a.ledger.read_text());print(json.dumps(check(x)))
    for mutate in (lambda t:t.update(physical_authority=True),lambda t:t.update(physical_qualification="PASS"),lambda t:t["stages"].pop(),lambda t:t["stages"][0].update(status="PASS"),lambda t:t["stages"][1].update(depends_on=[])):
        bad=copy.deepcopy(x);mutate(bad)
        try:check(bad)
        except ValueError:pass
        else:raise AssertionError("Unsafe qualification claim accepted")
    print("5 invalid qualification ledger claims rejected; physical readiness remains open.")
if __name__=="__main__":main()
