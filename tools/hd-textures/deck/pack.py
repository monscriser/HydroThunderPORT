"""pack.py <new files> <new pack>: links to pack-v2, and the new files in the place of the old ones."""
import os,sys,shutil
from pathlib import Path
n,o=map(Path,sys.argv[1:]);v=Path(os.path.realpath('pack-v2'));o.mkdir()
new={p.name for p in n.glob('*.dds')};old={p.name for p in v.glob('*.dds')};assert new<=old,new-old
for f in old-new:os.link(v/f,o/f)
for f in new:shutil.copyfile(n/f,o/f)
print(len(old),'files',len(new),'new')
