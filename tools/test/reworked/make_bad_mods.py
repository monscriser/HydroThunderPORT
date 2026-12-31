"""Packages a mod folder may receive and must survive. make_bad_mods.py <a good boat.zip> <out folder>
bad/<reason>[-n].zip has to be refused with that reason; good/ has the unusual ones that have to work."""
import io, json, pathlib, struct, sys, zipfile

src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
z = zipfile.ZipFile(src)
files = {n: z.read(n) for n in z.namelist() if not n.endswith("/")}
mod = json.loads(files["mod.json"])
glb = files[mod["model"]]
png = files[mod["preview"]]
(out / "bad").mkdir(parents=True, exist_ok=True)
(out / "good").mkdir(parents=True, exist_ok=True)


def write(where, items, method=zipfile.ZIP_DEFLATED):
    with zipfile.ZipFile(out / where, "w", method) as f:
        for name, data in items:
            info = name if isinstance(name, zipfile.ZipInfo) else zipfile.ZipInfo(name)
            info.compress_type = method
            f.writestr(info, data)


def bad(reason, items):
    write(f"bad/{reason}.zip", items)


def manifest(**change):
    m = json.loads(json.dumps(mod))
    for k, v in change.items():
        if v is None:
            m.pop(k, None)
        else:
            m[k] = v
    return json.dumps(m).encode()


base = [(n, d) for n, d in files.items()]
whole = src.read_bytes()
(out / "bad/zip-damaged-1.zip").write_bytes(whole[: len(whole) // 2])
(out / "bad/zip-damaged-2.zip").write_bytes(b"not a zip at all")
(out / "bad/zip-damaged-3.zip").write_bytes(b"")
flip = bytearray(whole)
for i in range(60, len(flip) // 2, 97):
    flip[i] ^= 0x5A
(out / "bad/zip-damaged-4.zip").write_bytes(flip)
bad("zip-path-1", base + [("../fora.txt", b"x")])
bad("zip-path-2", base + [("/tmp/fora.txt", b"x")])
bad("zip-path-3", base + [("C:/fora.txt", b"x")])
bad("zip-path-4", base + [("a/b/c/d/e/f/g/h/i.txt", b"x")])
bad("zip-program-1", base + [("instalar.exe", b"MZ")])
bad("zip-program-2", base + [("scripts/x.PY", b"print(1)")])
bad("zip-program-3", base + [("run.sh", b"#!/bin/sh")])
link = zipfile.ZipInfo("atalho.glb")
link.create_system = 3
link.external_attr = 0o120777 << 16
bad("zip-link", base + [(link, b"/etc/passwd")])
bad("zip-twice", base + [("MOD.JSON", manifest())])
bad("zip-too-big", base + [("zeros.bin", bytes(420 << 20))])
bad("zip-too-big-files", base + [(f"n/{i}.txt", b"") for i in range(600)])
bad("zip-no-model", [("leia.txt", b"oi")])
bad("zip-blend", [("barco.blend", b"BLENDER-v402")])
bad("zip-many", [("casco.glb", glb), ("motor.glb", glb[:-4] + b"\0\0\0\0")])
bad("mod-json", [("mod.json", b"{ nope"), ("a.glb", glb)])
bad("mod-version", [("mod.json", manifest(formatVersion=9)), (mod["model"], glb)])
bad("mod-model-1", [("mod.json", manifest(model="outro.glb")), (mod["model"], glb)])
bad("mod-model-2", [("mod.json", manifest(model="../x.glb")), (mod["model"], glb)])
bad("mod-id", [("mod.json", manifest(id="../../save")), (mod["model"], glb)])
bad("mod-axis", [("mod.json", manifest(up="+Z")), (mod["model"], glb)])
bad("glb-damaged-1", [("a.glb", glb[:20000])])
bad("glb-damaged-2", [("a.glb", b"glTF" + bytes(4000))])


def rewrite(change):
    n = struct.unpack_from("<I", glb, 12)[0]
    j = json.loads(glb[20 : 20 + n])
    change(j)
    t = json.dumps(j).encode()
    t += b" " * (-len(t) % 4)
    rest = glb[20 + n :]
    return struct.pack("<III", 0x46546C67, 2, 20 + len(t) + len(rest)) + struct.pack("<II", len(t), 0x4E4F534A) + t + rest


bad("glb-outside-1", [("a.glb", rewrite(lambda j: j["buffers"][0].update(uri="http://127.0.0.1/x.bin")))])
bad("glb-compressed", [("a.glb", rewrite(lambda j: j.update(extensionsRequired=["KHR_draco_mesh_compression"])))])
# a boat 80 km long, although the package says it is in metres
bad("mod-size", [("mod.json", manifest(metersPerUnit=1000, id="teste.enorme")), (mod["model"], glb)])

# Strange, and right.
write("good/so_o_modelo.zip", [("pasta/Meu Barco Ação.glb", glb)])
write("good/recompactado.zip", [("outra/Outro nome.glb", glb)], zipfile.ZIP_STORED)
write("good/comunidade.zip", [("boat.glb", glb), ("preview.png", png), ("mod.json", json.dumps({
    "formatVersion": 1, "id": "community.0b6f3f0a-1111-4222-8333-444455556666", "version": "1.0.0", "name": "Da comunidade", "author": "Pessoa <b>\u0007", "model": "boat.glb",
    "preview": "preview.png", "up": "+Y", "metersPerUnit": 1, "wakeNodes": mod["wakeNodes"], "turbo": {"boostNodes": mod["turbo"]["boostNodes"], "on": "Turbo_On", "off": "Turbo_Off"}}).encode())])
write("good/versao2.zip", [(n, manifest(version="1.0.10", name="Torque 28 B") if n == "mod.json" else d) for n, d in base])
write("good/glb_e_blend.zip", [("mod.json", manifest(id="teste.blend", name="Com fonte")), (mod["model"], glb), ("fonte.blend", b"BLENDER-v402")])
# The geometry in a file of its own, in the folder beside the model.
def apart(uri):
    whole = rewrite(lambda j: j["buffers"][0].update(uri=uri))
    n = struct.unpack_from("<I", whole, 12)[0]
    return struct.pack("<III", 0x46546C67, 2, 20 + n) + whole[12 : 20 + n], whole[28 + n :]
model, data = apart("../malha%20solta/dados.bin")
write("good/ao_lado.zip", [("barco/Ao lado.glb", model), ("malha solta/dados.bin", data)])
bad("glb-outside-2", [("a.glb", apart("../../dados.bin")[0]), ("dados.bin", data)])
bad("glb-outside-3", [("a.glb", apart("faltou.bin")[0])])
print(len(list((out / "bad").iterdir())), "bad,", len(list((out / "good").iterdir())), "unusual")

# The same boat twice without an id: the second one has another content (four spaces more in its JSON part).
def spaced(data):
    size = struct.unpack("<I", data[12:16])[0]
    return data[:8] + struct.pack("<II", len(data) + 4, size + 4) + data[16:20 + size] + b"    " + data[20 + size:]


write("good/sem_id_1.zip", [("Lancha.glb", glb)])
write("good/sem_id_2.zip", [("Lancha.glb", spaced(glb))])


# The same boat in centimetres, turned a quarter and away from the origin, with no word about it.
def wrapped(data, **where):
    size = struct.unpack("<I", data[12:16])[0]
    j = json.loads(data[20:20 + size])
    scene = j["scenes"][j.get("scene", 0)]
    j["nodes"].append({"name": "exportado", "children": scene["nodes"], **where})
    scene["nodes"] = [len(j["nodes"]) - 1]
    text = json.dumps(j).encode()
    text += b" " * (-len(text) % 4)
    rest = data[20 + size:]
    return data[:8] + struct.pack("<II", 20 + len(text) + len(rest), len(text)) + data[16:20] + text + rest


write("good/outra_medida.zip", [("Girado.glb", wrapped(glb, scale=[100, 100, 100], translation=[350, 120, -900],
                                                        rotation=[0, 0.70710678, 0, 0.70710678]))])
