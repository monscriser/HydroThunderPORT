"""Every code of the mods has its words, and every word a code: mod_words_check.py (from the root of the tree)."""
import pathlib, re
src = pathlib.Path(__file__).resolve().parents[3] / 'app' / 'src'
code = r'"((?:zip|mod|glb|jets|id|no|folder|size|paint|site|disk|skins)-[a-z-]+):?"'
used = set()
for f in ('ht_mod_store.h', 'ht_mod_build.h', 'ht_mod_mesh.h', 'ht_mod_shapes.h', 'ht_glb.h', 'ht_mod_catalog.h', 'ht_mod_view.h'):
    used |= set(re.findall(code, (src / f).read_text('utf8')))
known = set(re.findall(r'^    \{' + code, (src / 'ht_mod_words.h').read_text('utf8'), re.M))
print('without words:', sorted(used - known), 'without use:', sorted(known - used))
raise SystemExit(bool(used - known))
