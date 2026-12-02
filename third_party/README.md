# third_party

## lvgl — a dependency, not source

- Upstream: <https://github.com/lvgl/lvgl>, MIT licence.
- Pinned release: **v8.3.0** (`LVGL_VERSION_MAJOR 8`, `MINOR 3`, `PATCH 0`;
  `tools/fetch_lvgl.sh` defaults to this tag).
- Licence text: `lvgl/LICENCE.txt`, byte-identical. Nothing under `lvgl/` is
  modified — the only project-specific options live in `../config/lv_conf.h`,
  which LVGL picks up through `LV_CONF_INCLUDE_SIMPLE`.

**`lvgl/` does not exist in a fresh clone and is not tracked by git.** 121 MB of
third-party code is a clone tax with no upside, and a relative symlink breaks the
moment the repository is copied anywhere. One command produces it:

```sh
tools/fetch_lvgl.sh                        # shallow clone of v8.3.0
LVGL_DIR=/path/to/lvgl tools/fetch_lvgl.sh # or link a checkout you already have
```

The script is idempotent: if `third_party/lvgl` already holds a LVGL tree it does
nothing and says so; `--force` replaces it. If `git` is unavailable it falls back to
the GitHub release tarball.

`config/lv_conf.h` and the kernel compile unchanged against both the v8.3.0 release
and the `8.3.0-dev` source snapshot of the same API; the release is what a consumer
gets by default.
