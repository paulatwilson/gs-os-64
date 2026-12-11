#!/usr/bin/env python3
"""Build and run the Brain Tinker/worker smoke test on a new isolated GS/OS disk."""
import argparse
import os
import selectors
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'work/brain'

def run(*args):
    subprocess.run([str(x) for x in args], cwd=ROOT, check=True)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('model', type=Path)
    p.add_argument('tokenizer', type=Path)
    p.add_argument('--timeout', type=int, default=90)
    args = p.parse_args()
    if args.timeout < 1: p.error('timeout must be positive')
    model, tokenizer = args.model.resolve(), args.tokenizer.resolve()
    if not model.is_file() or not tokenizer.is_file(): p.error('model and tokenizer must exist')
    for required in ('build/tools/tkbuild', 'build/tools/mkvol', 'build/gsos64.elf', 'build/libgs.a', 'build/user/userland/lib/crt0.S.o'):
        if not (ROOT / required).is_file(): raise SystemExit(f'Missing {required}; build GS/OS first')
    if sys.platform == 'darwin':
        prefix = subprocess.check_output(['brew', '--prefix', 'llvm'], text=True).strip()
        clang, ar = Path(prefix) / 'bin/clang', Path(prefix) / 'bin/llvm-ar'
    else:
        clang, ar = 'clang', 'llvm-ar'
    linker = shutil.which('ld.lld')
    qemu = shutil.which('qemu-system-aarch64')
    if not linker or not qemu: raise SystemExit('ld.lld and qemu-system-aarch64 are required')
    folder = Path(tempfile.mkdtemp(prefix='gs-test-', dir=WORK))
    libs = folder / 'libs'; libs.mkdir()
    for name in ('crt0', 'libtinker', 'libtb', 'libink', 'libfoundry', 'libgs'):
        shutil.copy2(ROOT / 'build/tinker-libs' / name, libs / name)
    flags = ['--target=aarch64-none-elf', '-mcpu=cortex-a72', '-ffreestanding', '-fno-builtin',
             '-nostdlib', '-fno-stack-protector', '-fno-pic', '-fno-math-errno', '-ffunction-sections',
             '-fdata-sections', '-O2', '-std=gnu11', '-Iuserland/include', '-Icommon/include', '-Iuserland/toolbox']
    support = folder / 'support.o'; worker_obj = folder / 'worker.o'
    run(clang, *flags, '-c', 'tools/brain/brain_test_support.c', '-o', support)
    run(ar, 'r', libs / 'libtinker', support)
    run(clang, *flags, '-c', 'userland/commands/brain.c', '-o', worker_obj)
    worker = folder / 'brain'
    run(linker, '-T', 'userland/user.ld', '-nostdlib', '-S', '-z', 'max-page-size=4096', '--gc-sections',
        '-o', worker, worker_obj, 'build/user/userland/lib/crt0.S.o', 'build/libgs.a')
    init = folder / 'init'
    run('build/tools/tkbuild', '-builtin', ROOT / 'tinker/lib/Tinker.tnkl', '-lib', ROOT / 'tinker/lib',
        '-lib', ROOT / 'tools/brain', '-libs', libs, '-o', init, 'tools/brain/BrainOSTest.tnkr')
    disk = folder / 'disk.img'; mkvol = ROOT / 'build/tools/mkvol'
    run(mkvol, 'new', disk, '128', 'BrainCheck')
    run(mkvol, 'folder', disk, 'System')
    run(mkvol, 'folder', disk, 'System/Commands')
    run(mkvol, 'add', disk, init, 'System/init', 'SYS')
    run(mkvol, 'app', disk, 'System/Commands/brain', worker, 'brain', '', 'Brain worker')
    run(mkvol, 'add', disk, model, 'Model', 'DATA')
    run(mkvol, 'add', disk, tokenizer, 'Tokenizer', 'DATA')
    bad_model = folder / 'bad-model'
    with model.open('rb') as f: bad_model.write_bytes(f.read(28))
    run(mkvol, 'add', disk, bad_model, 'BadModel', 'DATA')
    bad_tokenizer = folder / 'bad-tokenizer'
    bad_tokenizer.write_bytes(b'\x0e\x00\x00\x00\x00')
    run(mkvol, 'add', disk, bad_tokenizer, 'BadTokenizer', 'DATA')
    cpu = ['-accel', 'hvf', '-cpu', 'host'] if sys.platform == 'darwin' else ['-cpu', 'cortex-a76']
    command = [qemu, '-M', 'virt', *cpu, '-m', '512M', '-global', 'virtio-mmio.force-legacy=false',
               '-drive', f'file={disk},format=raw,if=none,id=hd0', '-device', 'virtio-blk-device,drive=hd0',
               '-device', 'virtio-rng-device', '-display', 'none', '-serial', 'stdio', '-monitor', 'none',
               '-kernel', str(ROOT / 'build/gsos64.elf')]
    required = ('BRAIN-TINKER: pending status handled', 'BRAIN-TINKER: missing model handled',
                'BRAIN-TINKER: bad model handled', 'BRAIN-TINKER: bad tokenizer handled',
                'BRAIN-TINKER: repeated cancellation handled')
    captured = bytearray(); deadline = time.monotonic() + args.timeout
    proc = subprocess.Popen(command, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
    selector = selectors.DefaultSelector(); selector.register(proc.stdout, selectors.EVENT_READ)
    try:
        while time.monotonic() < deadline:
            if not selector.select(timeout=1):
                if proc.poll() is not None: break
                continue
            data = os.read(proc.stdout.fileno(), 8192)
            if not data: break
            captured.extend(data)
            text = captured.decode('utf-8', 'replace')
            if all(x in text for x in required) and ('BRAIN-TINKER: reply=' in text or 'BRAIN-TINKER: worker returned an error' in text):
                break
    finally:
        proc.terminate()
        try: proc.wait(timeout=5)
        except subprocess.TimeoutExpired: proc.kill(); proc.wait()
        selector.close()
    text = captured.decode('utf-8', 'replace')
    (folder / 'test.log').write_text(text, encoding='utf-8')
    for line in text.splitlines():
        if 'BRAIN-TINKER:' in line: print(line.strip())
    print('Test files kept in', folder)
    if not all(x in text for x in required): raise SystemExit('GS/OS test did not complete; see test.log')
    if 'BRAIN-TINKER: reply=' not in text:
        raise SystemExit('Worker fallback worked, but the model did not produce a complete valid reply; see test.log')
    print('GS/OS Tinker brain smoke test passed.')

if __name__ == '__main__': main()
