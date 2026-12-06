"""Build complete theme INI files from the retained personal color palettes."""

from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "res" / "themes"
OUTPUT = ROOT / "doc"
THEMES = (
    ("Notepad4 Solarized Light.ini", False),
    ("Notepad4 Tango Warm Dark.ini", True),
    ("Notepad4 Gruvbox Dark.ini", True),
    ("Notepad4 Gruvbox Light.ini", False),
)


def sections(text: str) -> dict[str, dict[str, str]]:
    result: dict[str, dict[str, str]] = {}
    section = ""
    for line in text.splitlines():
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1]
            result.setdefault(section, {})
        elif section and "=" in line and not line.startswith(";"):
            key, value = line.split("=", 1)
            result[section][key] = value
    return result


def merge(base: str, palette: str) -> str:
    colors = sections(palette)
    seen: set[tuple[str, str]] = set()
    output: list[str] = []
    section = ""

    def add_missing(name: str) -> None:
        for key, value in colors.get(name, {}).items():
            if (name, key) not in seen:
                output.append(f"{key}={value}")
                seen.add((name, key))

    for line in base.splitlines():
        if line.startswith("[") and line.endswith("]"):
            add_missing(section)
            section = line[1:-1]
        elif section in colors and "=" in line and not line.startswith(";"):
            key = line.split("=", 1)[0]
            if key in colors[section]:
                line = key + "=" + colors[section][key]
                seen.add((section, key))
        output.append(line)
    add_missing(section)
    for name, values in colors.items():
        if name not in sections(base):
            output.extend(("", f"[{name}]"))
            output.extend(f"{key}={value}" for key, value in values.items())
    return "\r\n".join(output).rstrip() + "\r\n"


def main() -> None:
    dark_base = (OUTPUT / "Notepad4 DarkTheme.ini").read_text(encoding="utf-16")
    for filename, is_dark in THEMES:
        palette = (SOURCE / filename).read_text(encoding="utf-16")
        content = merge(dark_base, palette) if is_dark else palette.rstrip() + "\r\n"
        (OUTPUT / filename).write_text(content, encoding="utf-16", newline="")


if __name__ == "__main__":
    main()
