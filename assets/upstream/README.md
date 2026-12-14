# Original Blobby Volley 2 assets

The files under `data/` are unmodified copies from the `data/` directory of
Blobby Volley 2 v1.1.1 (https://github.com/danielknobe/blobbyvolley2),
licensed GPL-2.0-or-later. `CREDITS.md` names their authors.

They are the source form of the baked ROM data in `assets/match/`. Regenerate
it inside the builder container with

    python3 -B tools/convert_match_assets.py assets/upstream/data assets/match

The ROM build reads only `assets/match/`. Keep these files unmodified.
