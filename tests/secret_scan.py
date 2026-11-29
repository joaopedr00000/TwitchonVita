"""Conservative tracked-text credential scan. Never print matched values."""
import pathlib, re, subprocess, sys
PATTERNS = [
    re.compile(rb"-----BEGIN (?:RSA |EC |OPENSSH |DSA |ENCRYPTED )?PRIVATE KEY-----"),
    re.compile(rb"\bgh[pousr]_[A-Za-z0-9]{30,}\b"),
    re.compile(rb"\bgithub_pat_[A-Za-z0-9_]{50,}\b"),
    re.compile(rb"\b(?:AKIA|ASIA)[A-Z0-9]{16}\b"),
]
def suspicious(raw):
    return any(p.search(raw) for p in PATTERNS)
def main():
    assert suspicious(b"ghp_"+b"a"*36)
    assert suspicious(b"-----BEGIN "+b"PRIVATE KEY-----")
    assert not suspicious(b"client_id=public_identifier")
    bad=[]
    for raw in subprocess.check_output(["git","ls-files","-z"]).split(b"\0"):
        if not raw: continue
        path=pathlib.Path(raw.decode())
        if path.as_posix()=="tests/secret_scan.py" or not path.is_file(): continue
        content=path.read_bytes()
        if b"\0" not in content and suspicious(content): bad.append(str(path))
    if bad:
        print("Potential secrets in tracked files:", *bad, sep="\n", file=sys.stderr)
        return 1
    print("PASS tracked-text credential pattern scan")
    return 0
if __name__=="__main__": sys.exit(main())
