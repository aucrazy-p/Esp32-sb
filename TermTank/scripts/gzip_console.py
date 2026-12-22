import gzip
import sys
from pathlib import Path

from console_page import render

source, sheet, target = map(Path, sys.argv[1:])
target.write_bytes(gzip.compress(render(source, sheet), mtime=0))
