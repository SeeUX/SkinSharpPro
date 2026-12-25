"""Make the legacy SDK typedefs usable with modern MSVC without editing the installed SDK."""
from pathlib import Path
import re
import sys

source, dest = map(Path, sys.argv[1:])
data = source.read_bytes()
def remove_defaults(match):
    return re.sub(rb"\s*=\s*(?:0|NULL|FALSE)(?=\s*[,)])", b"", match[0])

header = re.sub(rb"typedef\s+\w+\s*\(WINAPI\s*\*PFN_\w+\)\s*\([^;]+;", remove_defaults, data)
dest.parent.mkdir(exist_ok=True, parents=True)
dest.write_bytes(header)
