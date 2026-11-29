import pathlib, subprocess, sys, tempfile
script=pathlib.Path(__file__).resolve().parents[1]/"scripts/release_sign.py"
with tempfile.TemporaryDirectory() as directory:
    d=pathlib.Path(directory); priv=d/"private.pem"; pub=d/"public.pem"; vpk=d/"app.vpk"; m=d/"manifest.json"; sig=d/"manifest.sig"
    subprocess.run(["openssl","genpkey","-algorithm","Ed25519","-out",str(priv)],check=True)
    subprocess.run(["openssl","pkey","-in",str(priv),"-pubout","-out",str(pub)],check=True)
    vpk.write_bytes(b"test artifact")
    def run(mode,key):
        return subprocess.run([sys.executable,str(script),mode,str(vpk),str(m),str(sig),str(key),"1.34-test","a"*40])
    assert run("sign",priv).returncode==0
    assert run("verify",pub).returncode==0
    vpk.write_bytes(b"tampered artifact")
    assert run("verify",pub).returncode!=0
    vpk.write_bytes(b"test artifact")
    sig.write_bytes(bytes(64))
    assert run("verify",pub).returncode!=0
print("PASS signature and tampering tests")
