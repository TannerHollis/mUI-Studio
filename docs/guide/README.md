# The guide

The chapters in this folder become a PDF and a website. Install `pypdfium2` once, then
run this from the top of the repository:

```sh
python3 docs/guide/build.py
```

It writes `mUI-Studio-Guide.pdf` here, which is committed, and the website into
`out/site`, which isn't. To read the website, open `out/site/index.html`. The
build stops with a list if a link goes nowhere, an id is there twice, or a figure
has a color with no dark form.

`order.txt` lists the chapters. A new chapter is a file that starts with its number.
Use the Markdown that the existing chapters use.

The builder (`build.py`, `web`, `style.css`, `cover.html`) comes from
[mUI](https://github.com/TannerHollis/mUI) and keeps its license, Apache-2.0
(see [the license text](../../templates/LICENSE)). The chapters are GPL-3.0, like
the rest of Studio.
