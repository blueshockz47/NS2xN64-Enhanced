#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Namespace the bundled core after intra-core references are resolved."""
import re
import subprocess as sp
import sys
from pathlib import Path
cc,nm,objcopy,archive,out = sys.argv[1:]
out=Path(out)
raw=out.with_suffix(".raw.o")
sp.run([cc,"-nostdlib","-r","-Wl,-d,--whole-archive",archive,"-Wl,--no-whole-archive","-o",str(raw)],check=True)
api=set(re.findall(r"X\((retro_[a-z0-9_]+)\)",Path("src/core_select.h").read_text()))
api.add("r4300_emumode")
defined={s.split()[0] for s in sp.check_output([nm,"-P","-g","--defined-only",str(raw)],text=True).splitlines() if s.split()}
assert api and api<=defined
mapping=out.with_suffix(".symbols")
mapping.write_text("".join(f"{n} alt_{n}\n" for n in sorted(api)))
sp.run([objcopy,"--redefine-syms",str(mapping),str(raw),str(out)],check=True)
hidden=out.with_suffix(".local")
hidden.write_text("".join(n+"\n" for n in sorted(defined-api)))
sp.run([objcopy,"--localize-symbols",str(hidden),str(out)],check=True)
public={s.split()[0] for s in sp.check_output([nm,"-P","-g","--defined-only",str(out)],text=True).splitlines() if s.split()}
assert public=={"alt_"+n for n in api},public
raw.unlink()
