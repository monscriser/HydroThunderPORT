"""Every text the launcher's code throws needs a line in ht_error_text.h. Uso: error_text_check.py [repo]"""
import pathlib, re, sys

src = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path(__file__).parents[3]) / "app/src"
table = (src / "ht_error_text.h").read_text(encoding="utf8")
rows = re.findall(r'\{"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\}', table)
keys = {r[0] for r in rows}
problems = [f"duplicate: {k}" for k in keys if sum(r[0] == k for r in rows) > 1]
problems += [f"empty text: {r[0]}" for r in rows if not all(r)]
used = set()
names = ["ht_config_edit.h", "ht_content_install.cpp", "ht_diagnostic.h", "ht_dlc.h", "ht_extra_paths.h", "ht_launch.h", "ht_library_paths.h",
         "ht_auto_backup.h", "ht_save_backup.h", "ht_save_editor.h", "ht_setup_wizard.cpp", "ht_shader_cache.h", "ht_steam_shortcut.h", "ht_user_data.h",
         "ht_update_fetch.h", "ht_update_package.h", "ht_update_swap.h", "ht_updater.h", "ht_hd_pack.h"]
for name in names:
    text = (src / name).read_text(encoding="utf8")
    found = re.findall(r'runtime_error\("((?:[^"\\]|\\.)*)"\)', text) + re.findall(r'\.error = "([^"]+)"', text)
    if name.startswith("ht_update"):
        # A throw may choose between texts.
        found = [t for s in re.findall(r'throw std::runtime_error\((.*?)\);', text, re.S) for t in re.findall(r'"([^"]+)"', s) if t.endswith(".") and " " in t]
    if name == "ht_content_install.cpp":
        found += [t for t in re.findall(r'(?:return|[:?]) "([^"]+)"', text) if " " in t]  # CheckSource
        # A Require's text is always its last argument.
        found += [t for t in re.findall(r'"((?:[^"\\]|\\.)*)"\);', text) if " " in t]
    used |= set(found)
problems += [f"no translation: {t}" for t in sorted(used - keys)]
unused = keys - used - {"save Crc32 is not an integer", "save Version is not an integer"}
problems += [f"never thrown: {t}" for t in sorted(unused)]
print("\n".join(problems) or f"ok: {len(rows)} texts, {len(used)} in the code")
sys.exit(bool(problems))
