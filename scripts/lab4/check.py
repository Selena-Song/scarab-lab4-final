#!/usr/bin/env python3
"""Compile focused artificial-event checks; no traces, containers or jobs."""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(args, **kwargs):
    print(shlex.join(map(str, args)), flush=True)
    return subprocess.run(list(map(str, args)), check=True, text=True, **kwargs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sanitize', action='store_true',
                        help='enable AddressSanitizer and UndefinedBehaviorSanitizer')
    args = parser.parse_args()
    out = ROOT / 'src/build/lab4-checks'
    out.mkdir(parents=True, exist_ok=True)
    cc, cxx = os.environ.get('CC', 'gcc'), os.environ.get('CXX', 'g++')
    flags = ['-Wall', '-Wextra', '-Werror', '-O1', '-g']
    if args.sanitize:
        flags += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    include = '-I' + str(ROOT / 'src')
    tests = ROOT / 'tests/lab4'
    core = ROOT / 'src/prefetcher/scarab_pcperiod_core.cc'
    observer = ROOT / 'src/debug/scarab_b_metrics.cc'
    for name, sources, compiler, standard in [
        ('period', [core, tests / 'scarab_pcperiod_fixture.cc'], cxx, '-std=c++17'),
        ('observer', [observer, tests / 'scarab_b_metrics_fixture.cc'], cxx, '-std=c++17'),
        ('budget', [tests / 'scarab_lab4c_budget.c'], cc, '-std=c99'),
    ]:
        run([compiler, standard, *flags, include, *sources, '-o', out / name])
    run([out / 'period'])
    run([out / 'budget'])
    # Compile the actual reporting call site with a fresh off-path demand.
    # Testing bm_late alone would miss passing the merged request's wrong flag.
    memory_source = (ROOT / 'src/memory/memory.c').read_text()
    hook = re.search(r'if \(demand_hit_prefetch && type != MRT_DPRF && type != MRT_IPRF\)\s*\{'
                     r'.*?(bm_late\(.*?\);)', memory_source, re.S)
    if hook is None:
        raise RuntimeError('Late-event integration hook not found')
    harness = '''#include "debug/scarab_b_metrics.h"
enum { DEST_DCACHE, DEST_MLC };
struct Request { int destination; bool off_path, demand_match_prefetch; };
struct Demand { bool off_path; };
int main(int argc, char** argv) {
  if(argc!=2) return 2;
  bm_init(1,argv[1]); bm_start(1,1,1);
  Request prefetch{DEST_DCACHE,false,false}; Demand demand{true};
  auto* req=&prefetch; auto* op=&demand;
  req->off_path &= op->off_path;
  ''' + hook[1] + '''
  bm_finish(2,2,2,1); return 0;
}
'''
    (out / 'late_hook.cc').write_text(harness)
    run([cxx, '-std=c++17', *flags, include, observer, out / 'late_hook.cc',
         '-o', out / 'late_hook'])
    # C and C++ layouts must agree with the runtime metadata audit.
    run([cc, '-std=c99', *flags, '-DLINUX', '-DX86_64', '-DNO_DEBUG', include,
         '-c', tests / 'scarab_b_sizes.c', '-o', out / 'sizes.o'])
    run([cxx, '-std=c++17', *flags, include, core, out / 'sizes.o', '-o', out / 'sizes'])
    sizes = json.loads(run([out / 'sizes'], capture_output=True).stdout)
    expected_sizes = {'stride_entry': 72, 'stride_core': 24, 'stride_registry': 24,
                      'period_engine': 20800, 'period_filter': 12296}
    if sizes != expected_sizes:
        raise RuntimeError('Metadata layout changed: ' + repr(sizes))
    with tempfile.TemporaryDirectory(dir=out) as temp:
        temp = Path(temp)
        for mode in ('normal', 'reinit', 'disabled'):
            dest = temp / mode
            dest.mkdir()
            run([out / 'observer', dest, mode])
        late_dir = temp / 'late_hook'
        late_dir.mkdir()
        run([out / 'late_hook', late_dir])
        late = json.loads((late_dir / 'scarab_b_metrics.json').read_text())['levels']['DCACHE']
        if late['L'] != 0 or late['L_off'] != 1:
            raise RuntimeError('Off-path matching demand was labeled on path')
        normal = json.loads((temp / 'normal/scarab_b_metrics.json').read_text())
        if not normal['complete'] or normal['start'] != {'instructions': 50, 'fetched': 50, 'cycle': 100}:
            raise RuntimeError('Measurement boundaries differ')
        expected = {
            'DCACHE': dict(H=1, H_off=0, M=1, M_off=1, L=1, L_off=0, U=1),
            'MLC': dict(H=1, H_off=1, M=1, M_off=0, L=0, L_off=1, U=0),
        }
        for level, values in expected.items():
            for name, value in values.items():
                if normal['levels'][level][name] != value:
                    raise RuntimeError('Observer mismatch: ' + level + '/' + name)
        reset = json.loads((temp / 'reinit/scarab_b_metrics.json').read_text())
        if reset['complete'] or any(reset['start'].values()):
            raise RuntimeError('Reinitialization retained old measurement boundaries')
        if (temp / 'disabled/scarab_b_metrics.json').exists():
            raise RuntimeError('Disabled observer wrote output')
    print('PASS: predictor, final conf2 example, page/address bounds, filtering, feedback,')
    print('observer first-use/late/off-path/reset cases, and 229949-byte storage audit.')
    print('No benchmark simulations were run.')


if __name__ == '__main__':
    main()
