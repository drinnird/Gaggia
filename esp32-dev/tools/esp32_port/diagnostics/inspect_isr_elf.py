#!/usr/bin/env python3
"""Static ISR inventory, not cache-off qualification. Root identity comes from ELF symbols."""
import argparse
import bisect
import collections
import gzip
from pathlib import Path
import re
import subprocess

ROOTS = (
    '_ZN6gaggia6target12_GLOBAL__N_18zeroEdgeEPv',
    '_ZN6gaggia6target12_GLOBAL__N_112alarmExpiredEPv',
)
INSN = re.compile(r'^\s*([0-9a-fA-F]+):\s+(?:(?:[0-9a-fA-F]{2}|[0-9a-fA-F]{4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})\s+)+([a-z][a-z0-9.]*)\s*(.*)$')
DEST = re.compile(r'\b(?:0x)?([0-9a-fA-F]{6,16})\s*<([^>]+)>')


def symbols(table):
    """Only actual function symbols, never synthetic disassembly labels."""
    result = {}
    for line in table.splitlines():
        fields = line.split()
        if len(fields) < 5 or not re.fullmatch(r'[0-9a-fA-F]+', fields[0]):
            continue
        if 'F' not in fields[1:-3] or not re.fullmatch(r'[0-9a-fA-F]+', fields[-2]):
            continue
        section = fields[-3]
        if not section.startswith('.'):
            continue
        addr, size, name = int(fields[0], 16), int(fields[-2], 16), fields[-1]
        result.setdefault(addr, []).append((name, section, size))
    return result


def functions(table, disassembly):
    """Assign instructions by function extent, not by objdump label spelling."""
    syms = symbols(table)
    funcs = {}
    for addr, entries in syms.items():
        size = max(e[2] for e in entries)
        if not size:
            continue
        funcs[addr] = {'entries': entries, 'end': addr + size,
                       'calls': [], 'unresolved': [], 'instructions': 0}
    starts = sorted(funcs)
    for line in disassembly.splitlines():
        ins = INSN.match(line)
        if not ins:
            continue
        address, op, operands = ins.groups()
        pc = int(address, 16)
        i = bisect.bisect_right(starts, pc) - 1
        if i < 0:
            continue
        start = starts[i]; current = funcs[start]
        if pc >= current['end']:
            continue
        current['instructions'] += 1
        if op.startswith('callx') or op == 'jx':
            current['unresolved'].append((address, op, operands))
        elif op in ('call0', 'call4', 'call8', 'call12', 'j'):
            d = DEST.search(operands)
            if d:
                target = int(d[1], 16)
                if op == 'j' and start <= target < current['end']:
                    # Internal branches are not separate roots or call targets.
                    continue
                current['calls'].append((target, d[2]))
            else:
                current['unresolved'].append((address, op, operands))
    return funcs


# Adjacent literal-load evidence is a hint, not control-flow proof. Never
# discharge an unresolved call based on a previous textual instruction.
RAW_WORD = re.compile(r'^\s*([0-9a-fA-F]+):\s+((?:[0-9a-fA-F]{2}\s+){3}[0-9a-fA-F]{2})\s*$')

def literal_evidence(table, disassembly):
    words = {}; instructions = {}; names = {}
    for line in table.splitlines():
        f = line.split()
        if len(f) >= 5 and re.fullmatch(r'[0-9a-fA-F]+', f[0]):
            names.setdefault(int(f[0], 16), []).append((f[-1], f[-3]))
    for line in disassembly.splitlines():
        raw = RAW_WORD.match(line)
        if raw:
            words[int(raw[1], 16)] = int.from_bytes(bytes.fromhex(raw[2]), 'little')
        ins = INSN.match(line)
        if ins:
            addr, op, args = ins.groups()
            instructions[int(addr, 16)] = (op, args)
    hints = {}
    for pc, (op, args) in instructions.items():
        if not op.startswith('callx'):
            continue
        prev = instructions.get(pc-3) # l32r is three bytes on Xtensa
        if not prev or prev[0] != 'l32r':
            continue
        operands = prev[1].split(',', 1)
        if len(operands)!=2 or operands[0].strip()!=args.strip():
            continue
        match = DEST.search(operands[1])
        if not match:
            continue
        literal = int(match[1],16)
        if literal not in words:
            continue
        dest = words[literal]
        hints[pc]=(literal,dest,names.get(dest,[]))
    return hints


def report(table, disassembly, max_functions=250, require_project_iram=False):
    syms = symbols(table)
    funcs = functions(table, disassembly)
    hints = literal_evidence(table, disassembly)
    lines = ['STATIC EVIDENCE ONLY: NOT IRAM QUALIFICATION.',
             'Direct calls/tail jumps are inventoried; indirect calls, literals, data, ROM behavior, driver dispatch and cache-off timing require separate audit.',
             'No physical gate is enabled. A successful inventory must not be interpreted as ISR approval.', '']
    roots = []
    placement_errors = []
    for name in ROOTS:
        matches = [addr for addr, entries in syms.items() for e in entries if e[0] == name]
        if len(matches) != 1:
            placement_errors.append(f'Expected exactly one ELF function symbol {name}; found {len(matches)}')
        else:
            roots.append((matches[0], name))
    if len({a for a, _ in roots}) != len(roots):
        placement_errors.append('Distinct ISR roots unexpectedly share an address')
    for root, name in roots:
        lines.append(f'Root {name} at 0x{root:x}')
        visited = set(); queue = collections.deque([(root, name)]); flash = 0; unresolved = 0
        while queue and len(visited) < max_functions:
            addr, via = queue.popleft()
            f = funcs.get(addr)
            if addr in visited:
                continue
            visited.add(addr)
            if f is None:
                lines.append(f'  UNKNOWN destination 0x{addr:x} {via}'); unresolved += 1
                if addr == root or 'gaggia' in via or any('gaggia' in e[0] for e in syms.get(addr, [])):
                    placement_errors.append(f'Project function without auditable extent: {via} at 0x{addr:x}')
                continue
            entries = f['entries']; aliases = ', '.join(e[0] for e in entries)
            section_names = {e[1] for e in entries}
            project = addr == root or 'gaggia' in via or any('gaggia' in e[0] for e in entries)
            if project and (not all('iram' in s for s in section_names) or not f['instructions']):
                placement_errors.append(f'{aliases}: {sorted(section_names)}; decoded instructions={f["instructions"]}')
            if any('flash' in s for s in section_names):
                flash += 1
            lines.append(f'  {addr:08x} {",".join(sorted(section_names))} {aliases}')
            for call in f['calls']:
                target, target_name = call
                if 'gaggia' in target_name:
                    callee = funcs.get(target)
                    if callee is None:
                        placement_errors.append(f'Project function without auditable extent: {target_name} at 0x{target:x}')
                    elif not all('iram' in e[1] for e in callee['entries']) or not callee['instructions']:
                        placement_errors.append(f'Project direct destination not verified in IRAM: {target_name} at 0x{target:x}')
                if target not in visited:
                    queue.append(call)
            for site in f['unresolved']:
                lines.append('    UNRESOLVED ' + ' '.join(site)); unresolved += 1
                hint = hints.get(int(site[0],16))
                if hint:
                    literal,dest,names = hint
                    label = ', '.join(f'{name} [{section}]' for name,section in names) or 'unknown'
                    lines.append(f'      ADJACENT LITERAL HINT 0x{literal:08x} -> 0x{dest:08x} {label}; reachability unproven')
                    if any('flash' in section for _,section in names):
                        lines.append('      FLASH TARGET CANDIDATE: investigate branch reachability before cache-off registration')
        lines.append(f'  Summary: {len(visited)} addresses, {flash} flash-section functions, {unresolved} unresolved sites/destinations; traversal truncated={bool(queue)}')
        if queue:
            placement_errors.append('Traversal truncated')
        lines.append('')
    lines.append('Project direct-call IRAM placement: ' + ('FAIL' if placement_errors else 'PASS'))
    lines.extend('  ' + x for x in sorted(set(placement_errors)))
    if require_project_iram and placement_errors:
        print('\n'.join(lines), flush=True)
        raise ValueError('Project ISR placement gate failed (not a cache-off safety test)')
    return '\n'.join(lines)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('objdump'); p.add_argument('elf'); p.add_argument('--require-project-iram', action='store_true')
    p.add_argument('--evidence-dir', type=Path, help='Preserve raw objdump evidence even if the placement gate fails')
    a = p.parse_args()
    def run(flag, filename):
        data = subprocess.run([a.objdump, flag, a.elf], check=True, stdout=subprocess.PIPE, timeout=45).stdout
        if a.evidence_dir:
            with gzip.open(a.evidence_dir / filename, 'wb') as f:
                f.write(data)
        return data.decode('utf-8', errors='replace')
    print(report(run('-t', 'sdk_isr_symbols.txt.gz'), run('-d', 'sdk_isr_disassembly.txt.gz'), require_project_iram=a.require_project_iram))


if __name__ == '__main__':
    main()
