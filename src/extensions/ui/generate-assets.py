"""从现有页面模板生成可复现的 Gzip 静态资源"""
import argparse
import ast
import gzip
import hashlib
import io
from pathlib import Path
import re


UI = Path(__file__).resolve().parent
OUTPUT = UI / "Assets.generated.h"
LITERAL = re.compile(r'R"([A-Z]+)\((.*?)\)\1"|("(?:[^"\\]|\\.)*")|(\w+)', re.S)


def definition(file, name):
    source = file.read_text(encoding="utf-8")
    return source.split(f"{name}[] PROGMEM =", 1)[1]


def css_template(file, name, palette):
    result = []
    end = 0
    source = definition(file, name)
    for token in LITERAL.finditer(source):
        if ";" in source[end:token.start()]:
            break
        end = token.end()
        _, raw, quoted, macro = token.groups()
        if macro:
            variable = "--sws-config-" + macro.lower().replace("_", "-")
            palette[variable] = macro
            result.append(f"var({variable})")
        else:
            result.append(raw if raw is not None else ast.literal_eval(quoted))
    return "".join(result)


def asset(name, extension, source):
    data = source.encode("utf-8")
    compressed = io.BytesIO()
    with gzip.GzipFile(fileobj=compressed, mode="wb", mtime=0) as stream:
        stream.write(data)
    digest = hashlib.sha256(data).hexdigest()[:16]
    lines = [
        f'#define SWS_{name}_URL "/sws.{extension}?v={digest}"',
        f'#define SWS_{name}_HASH "{digest}"',
        f"const uint8_t sws{name}Gzip[] PROGMEM = {{",
    ]
    payload = compressed.getvalue()
    for offset in range(0, len(payload), 16):
        lines.append("  " + ", ".join(f"0x{value:02x}" for value in payload[offset:offset + 16]) + ",")
    return lines + ["};", ""]


def generate():
    palette = {}
    shared = css_template(UI / "Styles.h", "html_shared_styles", palette)
    css = re.fullmatch(r"\s*<style>(.*)</style>\s*", shared, re.S)[1]
    script = re.search(r'R"OPTI\((.*?)\)OPTI"', definition(UI / "Controls.h", "html_page_controls"), re.S)[1]
    assert script.strip().endswith("</script>")
    script = script[:script.rindex("</script>")]
    lines = ["#pragma once", "", "// 由 generate-assets.py 生成", ""]
    lines += asset("CSS", "css", css)
    lines += asset("JS", "js", script)
    lines += ['const char swsAssetPalette[] PROGMEM = "<style>:root{"']
    lines += [f'  "{variable}:" {value} ";"' for variable, value in palette.items()]
    lines += ['  "}</style>";', ""]
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    result = generate()
    if parser.parse_args().check:
        if not OUTPUT.exists() or OUTPUT.read_text(encoding="utf-8") != result:
            parser.exit(1, "静态资源过期，请重新运行 generate-assets.py\n")
    else:
        OUTPUT.write_bytes(result.encode("utf-8"))


if __name__ == "__main__":
    main()
