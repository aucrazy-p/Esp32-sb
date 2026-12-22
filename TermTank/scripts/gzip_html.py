import gzip
from pathlib import Path
import sys

source, target = map(Path, sys.argv[1:])
target.write_bytes(gzip.compress(source.read_bytes(), mtime=0))
