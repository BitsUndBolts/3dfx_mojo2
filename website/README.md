# MOJO2 website

The main page for MOJO2, https://mojo2.bitsundbolts.com. Plain HTML, nothing to build: open `index.html` in a browser.

Publishing (owner only, needs the private `bub_website_admin` repo next to this one): `python deploy.py` in the main
folder opens a menu with preview, publish and undo. Settings are in `site.json`, the web server's block in
`server/mojo2.caddy`. This README is not uploaded.

| File | What it is |
|---|---|
| `index.html` | The page, with its styles and script inside |
| `picture-test.html` | The nine tested cards and their picture. Its numbers are measured from screenshots and sit in the script |
| `boardview.html` | The board view. **Generated, don't edit it here:** `docs/boardview/build.py` writes it |
| `assets/` | Logo, screenshots and the Archivo font (SIL Open Font License) |

- Downloads are only linked to the
  [releases page](https://github.com/BitsUndBolts/3dfx_mojo2/releases), never to a single file. There is no copy here.
- `index.html` loads nothing from other servers. `boardview.html` loads its fonts from Google Fonts.
- Still to add: the video (there is a comment where it goes).
- The numbers in "Break something and see what MOJO2 says" come from MOJO2 2.18. The script
  lists the `/SIM:` option of each fault. Run them again if the health rating changes.
