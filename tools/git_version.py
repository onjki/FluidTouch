# Embed the short git hash as FLUIDTOUCH_GIT in include/build_info.h.
Import("env")

import subprocess
from pathlib import Path

rev = "unknown"
try:
    rev = subprocess.check_output(
        ["git", "rev-parse", "--short", "HEAD"],
        cwd=env.subst("$PROJECT_DIR"),
        text=True,
    ).strip()
except Exception:
    pass

header = Path(env.subst("$PROJECT_DIR")) / "include" / "build_info.h"
text = "#pragma once\n#define FLUIDTOUCH_GIT \"%s\"\n" % rev
if not header.exists() or header.read_text() != text:
    header.write_text(text)
