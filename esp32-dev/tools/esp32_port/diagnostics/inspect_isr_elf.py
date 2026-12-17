#!/usr/bin/env python3
"""Evidence-only static ISR call-site inventory. A successful inspection is NOT IRAM approval."""
import argparse
import collections
import re
import subprocess

HEADER = re.compile(r'^\s*([0-9a-fA-F]+) <([^>]+)>:$')
# Xtensa objdump emits a tab between bytes and mnemonic; also accept spaces.
INSN = re.compile(r'^\s*([0-9a-fA-F]+):\s+(?:(?:[0-9a-fA-F]{2}|[0-9a-fA-F]{4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})\s+)+([a-z][a-z0-9.]*)\s*(.*)$')
DEST = re.compile(r'\b(?:0x)?([0-9a-fA-F]{6,16})\s*<([^>]+)>')


def sections(table):
    result = {}
    for line in table.splitlines():
        fields = line.split()
        if len(fields) < 4 or not re.fullmatch(r'[0-9a-fA-F]+', fields[0]):
            continue
        section = next((x for x in fields[1:-1] if x.startswith('.') or x in ('*ABS*', '*UND*')), None)
        if section:
            result[fields[-1]] = section
    return result


def functions(disassembly):
    funcs = {}
    current = None
    for line in disassembly.splitlines():
        h = HEADER.match(line)
        if h:
            addr, name = int(h[1], 16), h[2]
            current = funcs.setdefault(addr, {'name': name, 'calls': [], 'unresolved': []})
            continue
        ins = INSN.match(line)
        if not ins or current is None:
            continue
        address, op, operands = ins.groups()
        if op.startswith('callx') or op == 'jx':
            current['unresolved'].append((address, op, operands))
        elif op in ('call0', 'call4', 'call8', 'call12', 'j'):
            d = DEST.search(operands)
            if d:
                if op == 'j' and (d[2] == current['name'] or d[2].startswith(current['name']+'+')):
                    continue
                current['calls'].append((int(d[1], 16), d[2]))
            elif op != 'j':
                current['unresolved'].append((address, op, operands))
    return funcs


def report(table, disassembly, max_functions=250, require_project_iram=False):
    sect = sections(table)
    funcs = functions(disassembly)
    roots = [addr for addr, f in funcs.items() if ('zeroEdgeEPv' in f['name'] or 'alarmExpiredEPv' in f['name'])]
    if len(roots) != 2:
        raise ValueError(f'Expected two shadow ISR roots; found {len(roots)}')
    lines = ['STATIC EVIDENCE ONLY: NOT IRAM QUALIFICATION.',
             'Direct calls/tail jumps are inventoried; indirect calls, literals, data, ROM behavior, driver dispatch and cache-off timing require separate audit.',
             'No physical gate is enabled. A successful inventory must not be interpreted as ISR approval.', '']
    placement_errors = []
    for root in roots:
        lines.append(f'Root {funcs[root]["name"]} at 0x{root:x}')
        visited = set(); queue = collections.deque([root]); flash = 0; unresolved = 0
        while queue and len(visited) < max_functions:
            addr = queue.popleft()
            if addr in visited:
                continue
            visited.add(addr)
            f = funcs.get(addr)
            if f is None:
                lines.append(f'  UNKNOWN destination 0x{addr:x}'); unresolved += 1; continue
            section = sect.get(f['name'], 'UNKNOWN')
            if (addr == root or 'gaggia' in f['name']) and 'iram' not in section:
                placement_errors.append(f'{f["name"]}: {section}')
            if 'flash' in section:
                flash += 1
            lines.append(f'  {addr:08x} {section} {f["name"]}')
            for call in f['calls']:
                if call[0] not in visited:
                    queue.append(call[0])
            for site in f['unresolved']:
                lines.append('    UNRESOLVED ' + ' '.join(site)); unresolved += 1
        lines.append(f'  Summary: {len(visited)} addresses, {flash} flash-section functions, {unresolved} unresolved sites/destinations; traversal truncated={bool(queue)}')
        if queue:
            placement_errors.append('Traversal truncated')
        lines.append('')
    lines.append('Project direct-call IRAM placement: ' + ('FAIL' if placement_errors else 'PASS'))
    lines.extend('  ' + x for x in sorted(set(placement_errors)))
    if require_project_iram and placement_errors:
        print('\n'.join(lines))
        raise ValueError('Project ISR placement gate failed (not a cache-off safety test)')
    return '\n'.join(lines)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('objdump'); p.add_argument('elf'); p.add_argument('--require-project-iram', action='store_true'); a = p.parse_args()
    def run(flag):
        return subprocess.run([a.objdump, flag, a.elf], check=True, stdout=subprocess.PIPE, text=True, errors='replace', timeout=45).stdout
    print(report(run('-t'), run('-d'), require_project_iram=a.require_project_iram))


if __name__ == '__main__':
    main()
