from pathlib import Path
import re
for p in Path("src").rglob("*"):
    if p.suffix not in (".c", ".h"):
        continue
    s=p.read_text(encoding="utf-8-sig")
    assert not re.search(r"CURLOPT_SSL_VERIFY(?:PEER|HOST)\s*,\s*0[Ll]?\s*\)",s),str(p)
    assert "sceHttpsDisableOption(" not in s,str(p)
print("PASS: no explicit TLS verification bypass")
