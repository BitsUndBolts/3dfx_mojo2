#!/usr/bin/env python3
r"""mojo2.bitsundbolts.com - publish with the shared tool in bub_website_admin (settings: site.json).

    python deploy.py                the menu (lists to pick from; shows each command before it runs)
    python deploy.py preview        look first: http://localhost:8400
    python deploy.py deploy         upload a new version and switch to it (a new site starts locked)
    python deploy.py caddy          after changing server/mojo2.caddy: install it on the server
    python deploy.py status         versions, live version, switches
    python deploy.py undo           back to the previous version   (use VERSION: any listed version)
    python deploy.py lock | unlock | maintenance | offline | online

Needs the bub_website_admin repo next to this one (P:\git\bub_website_admin).
"""
import runpy
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOL = HERE.parent / "bub_website_admin" / "tools" / "site.py"
if not TOOL.is_file():
    sys.exit(f"needs {TOOL} (the bub_website_admin repo next to this one)")
sys.argv = [str(TOOL), "--repo", str(HERE)] + sys.argv[1:]
runpy.run_path(str(TOOL), run_name="__main__")
