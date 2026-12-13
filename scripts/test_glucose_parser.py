"""Compile the actual Nightscout field-conversion helpers with a small host Entry adapter."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
os.chdir(root)
source = (root / 'src/nightscout_client.cpp').read_text(encoding='utf-8')
start = source.index('static bool entryToCstr(')
end = source.index('bool NightscoutClient::parseV2Properties(', start)
output = root / '.pio/glucose-parser-check'
output.mkdir(parents=True, exist_ok=True)
(output / 'production.inc').write_text(source[start:end], encoding='utf-8')
cxx = os.environ.get('CXX') or shutil.which('g++')
if not cxx and os.name == 'nt':
    cached = Path(tempfile.gettempdir()) / 't-display-render-mingw/bin/g++.exe'
    if cached.exists():
        cxx = str(cached)
if not cxx:
    raise SystemExit('A host GCC C++ compiler is required (set CXX).')
os.environ['PATH'] = str(Path(cxx).parent) + os.pathsep + os.environ.get('PATH', '')
executable = output / ('glucose-parser.exe' if os.name == 'nt' else 'glucose-parser')
command = [cxx, '-std=gnu++14', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
           '-Isrc', '-I' + str(output), 'test/test_glucose_parser.cpp', '-o', str(executable)]
if os.name == 'nt':
    command.append('-static')
subprocess.run(command, check=True)
subprocess.run([str(executable)], check=True)
