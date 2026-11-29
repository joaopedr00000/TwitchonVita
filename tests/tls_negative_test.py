from pathlib import Path
import http.server
import os
import ssl
import subprocess
import tempfile
import threading
import shutil

root = Path(__file__).resolve().parents[1]
def run(*cmd, **kwargs):
    return subprocess.run(cmd, check=True, **kwargs)
def keypair(directory, name):
    key = directory / (name + ".key")
    csr = directory / (name + ".csr")
    run("openssl","req","-new","-newkey","rsa:2048","-nodes","-keyout",str(key),"-out",str(csr),"-subj","/CN=localhost",stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    return key, csr
def rootca(directory, name):
    key = directory / (name + ".key")
    crt = directory / (name + ".crt")
    run("openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","2","-keyout",str(key),"-out",str(crt),"-subj","/CN="+name,"-addext","basicConstraints=critical,CA:TRUE",stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    return key,crt
def leaf(directory, name, ca, hostname, expired=False):
    key,csr = keypair(directory,name)
    cert = directory / (name+".crt")
    ext = directory / (name+".ext")
    ext.write_text("subjectAltName=DNS:"+hostname+"\nextendedKeyUsage=serverAuth\n")
    if expired:
        cfg=directory/"ca.conf"
        (directory/"index.txt").touch()
        (directory/"serial").write_text("1000\n")
        cfg.write_text("[ca]\ndefault_ca=local\n[local]\ndatabase="+str(directory/"index.txt")+"\nserial="+str(directory/"serial")+"\nnew_certs_dir="+str(directory)+"\ncertificate="+str(ca[1])+"\nprivate_key="+str(ca[0])+"\ndefault_md=sha256\npolicy=any\n[any]\ncommonName=supplied\n")
        run("openssl","ca","-batch","-config",str(cfg),"-startdate","20000101000000Z","-enddate","20010101000000Z","-extfile",str(ext),"-in",str(csr),"-out",str(cert),"-notext",stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    else:
        run("openssl","x509","-req","-in",str(csr),"-CA",str(ca[1]),"-CAkey",str(ca[0]),"-CAcreateserial","-days","2","-out",str(cert),"-extfile",str(ext),stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    return key,cert
class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Length","2")
        self.send_header("Connection","close")
        self.end_headers()
        self.wfile.write(b"OK")
        self.wfile.flush()
    def log_message(self,*args): pass
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    ca=rootca(p,"test-root")
    rogue=rootca(p,"rogue-root")
    bundle=p/"ca.pem"
    bundle.write_bytes(Path("/etc/ssl/certs/ca-certificates.crt").read_bytes()+b"\n"+ca[1].read_bytes())
    run("cmake","-DINPUT="+str(bundle),"-DOUTPUT="+str(p/"vt_ca_bundle.h"),"-P",str(root/"cmake/embed_ca.cmake"))
    flags=subprocess.check_output(["pkg-config","--cflags","--libs","libcurl","openssl"],text=True).split()
    binary=p/"test"
    run("gcc","-Wall","-Wextra","-Werror","-I"+str(root/"src"),"-I"+str(p),str(root/"tests/tls_negative_test.c"),str(root/"src/tls_trust.c"),"-o",str(binary),*flags)
    callback=p/"callback-test"
    run("gcc","-Wall","-Wextra","-Werror","-DVT_TLS_FORCE_CALLBACK","-I"+str(root/"src"),"-I"+str(p),str(root/"tests/tls_negative_test.c"),str(root/"src/tls_trust.c"),"-o",str(callback),*flags)
    direct=p/"direct-test"
    run("gcc","-Wall","-Wextra","-Werror","-I"+str(root/"src"),"-I"+str(p),str(root/"tests/irc_tls_test.c"),str(root/"src/irc_tls.c"),str(root/"src/tls_trust.c"),"-o",str(direct),*flags)
    for name,authority,host,expired,expected in [("valid",ca,"localhost",False,0),("hostname",ca,"wrong.invalid",False,60),("expired",ca,"localhost",True,60),("rogue",rogue,"localhost",False,60)]:
        key,crt=leaf(p,name,authority,host,expired)
        server=http.server.HTTPServer(("127.0.0.1",0),Handler)
        ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.minimum_version=ssl.TLSVersion.TLSv1_2
        ctx.load_cert_chain(crt,key);server.socket=ctx.wrap_socket(server.socket,server_side=True)
        t=threading.Thread(target=server.serve_forever,daemon=True);t.start()
        try:
            run(str(binary),"https://localhost:"+str(server.server_port)+"/",str(expected))
            run(str(callback),"https://localhost:"+str(server.server_port)+"/",str(expected))
            run(str(direct),str(server.server_port),str(expected))
        finally: server.shutdown();server.server_close();t.join()
print("PASS valid TLS; rejected hostname mismatch, expired certificate and untrusted CA")
