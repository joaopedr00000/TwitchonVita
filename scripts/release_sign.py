"""Offline Ed25519 signature of an exact VPK manifest. Keep private keys outside Git."""
import argparse, hashlib, json, pathlib, re, subprocess
def manifest(vpk, version, commit):
    if not re.fullmatch(r"[0-9a-f]{40}",commit): raise ValueError("Expected full Git commit SHA")
    if not re.fullmatch(r"[0-9]+\.[0-9]+(?:\.[0-9]+)?(?:-[A-Za-z0-9.-]+)?",version): raise ValueError("Invalid version")
    return {"file":vpk.name,"sha256":hashlib.sha256(vpk.read_bytes()).hexdigest(),"size":vpk.stat().st_size,"title_id":"VTWI00001","version":version,"commit":commit}
def canonical(obj):
    return (json.dumps(obj,sort_keys=True,separators=(",",":"))+"\n").encode()
def main():
    p=argparse.ArgumentParser()
    p.add_argument("mode",choices=["sign","verify"]); p.add_argument("vpk",type=pathlib.Path)
    p.add_argument("manifest",type=pathlib.Path); p.add_argument("signature",type=pathlib.Path)
    p.add_argument("key",type=pathlib.Path); p.add_argument("version"); p.add_argument("commit")
    a=p.parse_args()
    expected=canonical(manifest(a.vpk,a.version,a.commit))
    if a.mode=="sign":
        a.manifest.write_bytes(expected)
        subprocess.run(["openssl","pkeyutl","-sign","-rawin","-inkey",str(a.key),"-in",str(a.manifest),"-out",str(a.signature)],check=True)
    else:
        if a.manifest.read_bytes()!=expected: raise SystemExit("Manifest or VPK mismatch")
        subprocess.run(["openssl","pkeyutl","-verify","-rawin","-pubin","-inkey",str(a.key),"-in",str(a.manifest),"-sigfile",str(a.signature)],check=True)
if __name__=="__main__": main()
