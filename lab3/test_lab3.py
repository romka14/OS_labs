from pathlib import Path
import subprocess
import tempfile
import random
import json
import time
import psutil

root = Path(__file__).resolve().parent
results = []

def check(name, data, expected, code=0, message=None, bad_path=False):
    with tempfile.TemporaryDirectory(dir=root) as directory:
        output = Path(directory) / 'result with spaces.txt'
        if bad_path:
            output = Path(directory) / 'missing' / 'result.txt'
        run = subprocess.run([str(root / 'parent.exe')],
                             input=str(output).encode() + b'\n' + data,
                             capture_output=True, timeout=15, cwd=root.parent)
        actual = ''
        if output.exists():
            actual = output.read_text()
        assert run.returncode == code, (name, run.returncode, run.stderr)
        assert actual == expected, (name, actual[:200], expected[:200])
        text = (run.stdout + run.stderr).decode(errors='replace')
        if message:
            assert message in text, (name, text)
        results.append({'test': name, 'exit_code': run.returncode, 'output': text})

check('valid values and truncation', b'100 5 2\n-20 4\n7\n1 2 3\n-7 2\n', '10\n-5\n7\n0\n-3\n')
check('invalid numbers and overflow', b'12 abc\n2147483648\n-2147483648 -1\n\n9 3\n', '3\n', message='Invalid input')
check('division by zero stops both processes', b'8 2\n9 3 0\n55 1\n', '4\n', message='Division by zero')
check('long line across mapping chunks', b'100 ' + b'1 ' * 10000 + b'\n', '100\n')
check('EOF without newline', b'81 3 3', '9\n')
check('EOF exactly at chunk boundary', b'7' + b' ' * 4095, '7\n')
check('empty input after filename', b'', '')
check('CRLF and tabs', b'100\t5\t2\r\n-2147483648 1\r\n', '10\n-2147483648\n')
check('embedded zero rejected', b'12\x00 2\n8 2\n', '4\n', message='Invalid input')
check('missing output directory', b'5 1\n', '', code=1, message='Child initialization', bad_path=True)
rng = random.Random(12345)
lines = []
answers = []
for _ in range(200):
    numbers = [rng.randint(-100000, 100000)]
    for _ in range(rng.randint(0, 12)):
        divisor = 0
        while divisor == 0:
            divisor = rng.randint(-10, 10)
        numbers.append(divisor)
    value = numbers[0]
    for divisor in numbers[1:]:
        value = int(value / divisor)
    lines.append(' '.join(map(str, numbers)))
    answers.append(str(value))
check('200 random reference comparisons', ('\n'.join(lines)+'\n').encode(), '\n'.join(answers)+'\n')
run = subprocess.run([str(root/'parent.exe')], input=b'\n', capture_output=True, timeout=10)
assert run.returncode == 1 and b'File name is empty' in run.stderr
results.append({'test': 'empty filename', 'exit_code': run.returncode})
for victim in ['parent', 'child']:
    with tempfile.TemporaryDirectory(dir=root) as directory:
        proc = subprocess.Popen([str(root/'parent.exe')], stdin=subprocess.PIPE,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        proc.stdin.write((str(Path(directory)/'result.txt')+'\n').encode())
        proc.stdin.flush()
        deadline = time.monotonic() + 5
        children = []
        while time.monotonic() < deadline:
            children = psutil.Process(proc.pid).children()
            if children and (Path(directory)/'result.txt').exists():
                break
            time.sleep(0.02)
        assert children, 'Child did not start'
        child = children[0]
        if victim == 'parent':
            proc.terminate()
            proc.wait(timeout=5)
            child.wait(timeout=5)
        else:
            child.kill()
            child.wait(timeout=5)
            proc.stdin.close()
            proc.wait(timeout=5)
            assert proc.returncode == 1
        proc.stdout.close()
        proc.stderr.close()
        if not proc.stdin.closed:
            proc.stdin.close()
        results.append({'test': 'forced termination of '+victim, 'passed': True})
(root / 'test_results.json').write_text(json.dumps(results, ensure_ascii=False, indent=2), encoding='utf-8')
print(f'{len(results)} tests passed')
