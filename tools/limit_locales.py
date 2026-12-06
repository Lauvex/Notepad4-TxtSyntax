"""Keep only Simplified Chinese projects in the local locale solution."""

from pathlib import Path


SOLUTION = Path(__file__).resolve().parents[1] / "locale" / "Locale.sln"
KEEP = ("{14E1F7FB-7F84-4D06-AF55-378DFD7519DF}",
        "{F37FF010-CCB6-4FCB-9598-66076C15BFBD}")


def main() -> None:
    output = []
    keep_project = True
    in_project_config = False
    for line in SOLUTION.read_text(encoding="utf-8-sig").splitlines():
        if line.startswith("Project("):
            keep_project = any(guid in line for guid in KEEP)
        if line.startswith("\tGlobalSection(ProjectConfigurationPlatforms)"):
            in_project_config = True
        if keep_project and (not in_project_config or
                             line.startswith("\tGlobalSection") or
                             line.startswith("\tEndGlobalSection") or
                             any(guid in line for guid in KEEP)):
            output.append(line)
        if line == "EndProject":
            keep_project = True
        if in_project_config and line.startswith("\tEndGlobalSection"):
            in_project_config = False
    SOLUTION.write_text("\r\n".join(output) + "\r\n", encoding="utf-8-sig", newline="")


if __name__ == "__main__":
    main()
