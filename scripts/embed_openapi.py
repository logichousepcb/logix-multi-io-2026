# PlatformIO pre-build script: embeds docs/openapi.yaml into the firmware as
# OPENAPI_YAML (served at /api/v1/openapi.yaml). The YAML file is the single
# source of truth for the API documentation.
import os

Import("env")  # noqa: F821  (provided by PlatformIO)

src = os.path.join(env["PROJECT_DIR"], "docs", "openapi.yaml")  # noqa: F821
out_dir = os.path.join(env.subst("$BUILD_DIR"), "generated")  # noqa: F821
out = os.path.join(out_dir, "openapi_spec.h")

with open(src, "r", encoding="utf-8") as f:
    spec = f.read()
if ')OPENAPI"' in spec:
    raise SystemExit("docs/openapi.yaml must not contain the text )OPENAPI\"")

header = ("#pragma once\n// Generated from docs/openapi.yaml by scripts/embed_openapi.py - do not edit.\n"
          "#include <pgmspace.h>\nconst char OPENAPI_YAML[] PROGMEM = R\"OPENAPI(" + spec + ")OPENAPI\";\n")

os.makedirs(out_dir, exist_ok=True)
old = open(out, encoding="utf-8").read() if os.path.exists(out) else None
if old != header:  # only touch the file when the spec changed (avoids needless rebuilds)
    with open(out, "w", encoding="utf-8") as f:
        f.write(header)
env.Append(CPPPATH=[out_dir])  # noqa: F821
