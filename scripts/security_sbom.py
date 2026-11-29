"""Inventory actual SDK archives and pkg-config metadata. Not a complete transitive SBOM."""
import hashlib, json, os, pathlib, sys
p=pathlib.Path(sys.argv[1])
components=[]
for line in (p/"libraries.sha256").read_text().splitlines():
    digest, path=line.split(maxsplit=1)
    name=pathlib.Path(path).name
    aliases={"libcurl.a":"libcurl","libssl.a":"openssl","libcrypto.a":"openssl","libpng16.a":"libpng","libjpeg.a":"libjpeg","libz.a":"zlib","libzstd.a":"libzstd","libvita2d.a":"vita2d"}
    component={"type":"library","name":name,"hashes":[{"alg":"SHA-256","content":digest}],"properties":[{"name":"vita:library","value":path}]}
    key=aliases.get(name,name)
    candidates=[p/(key+".pc"),p/(key+"16.pc"),p/("lib"+key+".pc")]
    for pc in candidates:
        if pc.is_file():
            version=next((s.split(":",1)[1].strip() for s in pc.read_text(errors="replace").splitlines() if s.startswith("Version:")),None)
            if version: component["version"]=version; break
    components.append(component)
if not components: raise SystemExit("No SDK library archives found")
doc={"bomFormat":"CycloneDX","specVersion":"1.5","version":1,"metadata":{"component":{"type":"application","name":"TwitchonVita","version":"1.34-security-experimental"},"properties":[{"name":"git:commit","value":os.environ.get("GITHUB_SHA","unknown")},{"name":"inventory:scope","value":"Selected SDK archives; transitive dependency and CVE review still required."}]},"components":components}
pathlib.Path(sys.argv[2]).write_text(json.dumps(doc,indent=2)+"\n")
