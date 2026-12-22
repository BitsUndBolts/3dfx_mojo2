# MOJO2 website

The main page for MOJO2. Plain HTML, nothing to build: open `index.html` in a browser, or copy this folder to a web
server as it is.

| File | What it is |
|---|---|
| `index.html` | The page, with its styles and script inside |
| `boardview.html` | The board view. **Generated, don't edit it here:** `docs/boardview/build.py` writes it |
| `assets/` | Logo, screenshots and the Archivo font (SIL Open Font License) |

- Downloads are only linked to the
  [releases page](https://github.com/BitsUndBolts/3dfx_mojo2/releases), never to a single file. There is no copy here.
- `index.html` loads nothing from other servers. `boardview.html` loads its fonts from Google Fonts.
- Still to add: the video (there is a comment where it goes) and the final address in the `<head>`, for the preview
  picture when someone shares the link.
- The numbers in "Break something and see what MOJO2 says" come from MOJO2 2.14. The script lists the `/SIM:` option of
  each fault. Run them again if the health rating changes.
