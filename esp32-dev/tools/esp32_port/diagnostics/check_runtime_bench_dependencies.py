import hashlib,pathlib
p=pathlib.Path(__file__).resolve().parent.parent
r=p/'runtime_bench/include'; files=[f for f in r.rglob('*.h') if f.relative_to(r).parts[0] in ('control','psm','target')];assert len(files)==26;assert r/"target/AutoStopPolicy.h" in files
for f in files:
    original=p/f.relative_to(r);assert f.read_bytes()==original.read_bytes(),f'dependency differs: {f.relative_to(r)}'
print(f'{len(files)} exact controller/service dependency copies match development source.')
