"""Signed SMB 2 fixture. Run with impacket installed; binds loopback only."""
import sys
from artwork_fixture import png, varied_png
from pathlib import Path
from tempfile import TemporaryDirectory
from impacket import ntlm, smbserver
with TemporaryDirectory(prefix="ns64-smb-test-") as tmp:
    share = Path(tmp, "N64")
    share.mkdir()
    payload = Path(sys.argv[1]).read_bytes()
    (share / "Diagnostic.Z64").write_bytes(payload)
    (share / "Corrupt.n64").write_bytes(b"X" * 8192)
    (share / "Tiny.v64").write_bytes(b"bad")
    (share / "Folder.z64").mkdir()
    (share / "Nested").mkdir()
    (share / "Nested" / "Other.z64").write_bytes(payload)
    artwork = Path(tmp, "Artwork", "Nintendo 64", "Nested")
    artwork.mkdir(parents=True)
    (artwork / "Other.png").write_bytes(png())
    (artwork / "Large.png").write_bytes(varied_png(1850,1800))
    (artwork / "Huge.png").write_bytes(b"x" * (24 * 1024 * 1024 + 128))
    server = smbserver.SimpleSMBServer(listenAddress="127.0.0.1", listenPort=1445)
    server.setSMB2Support(True)
    server.addShare("ROMS", tmp, readOnly="yes")
    server.addCredential("fixture", 0, ntlm.compute_lmhash("only-for-test"), ntlm.compute_nthash("only-for-test"))
    print("ready", flush=True)
    server.start()
