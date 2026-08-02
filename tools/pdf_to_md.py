"""
pdf_to_md.py
Converts all PDFs in the current directory (and additional/) to .md files.
Run from: cpp_port/resources/
"""

import os
import re
import pypdf

DIRS = [
    ".",
    "additional",
]

def pdf_to_markdown(pdf_path: str) -> str:
    reader = pypdf.PdfReader(pdf_path)
    sections = []

    for i, page in enumerate(reader.pages):
        text = page.extract_text() or ""

        # Normalise line endings
        text = text.replace("\r\n", "\n").replace("\r", "\n")

        lines = text.split("\n")
        out_lines = []
        for line in lines:
            stripped = line.strip()
            if not stripped:
                out_lines.append("")
                continue

            # Heuristic: all-caps short lines → H2 heading
            if stripped.isupper() and len(stripped) < 80 and len(stripped.split()) < 12:
                out_lines.append(f"\n## {stripped}\n")
            # Heuristic: numbered section headers like "1.", "2.1", "A."
            elif re.match(r'^(\d+\.)+\s+\S', stripped) or re.match(r'^[A-Z]\.\s+\S', stripped):
                out_lines.append(f"\n### {stripped}\n")
            else:
                out_lines.append(stripped)

        sections.append(f"\n\n---\n<!-- page {i+1} -->\n\n" + "\n".join(out_lines))

    return "\n".join(sections)


def main():
    script_dir = os.path.dirname(os.path.abspath(__file__))
    converted = []

    for subdir in DIRS:
        search_dir = os.path.join(script_dir, subdir)
        if not os.path.isdir(search_dir):
            continue

        for fname in sorted(os.listdir(search_dir)):
            if not fname.lower().endswith(".pdf"):
                continue

            pdf_path = os.path.join(search_dir, fname)
            stem = os.path.splitext(fname)[0]
            # Place .md next to the PDF
            md_path = os.path.join(search_dir, stem + ".md")

            print(f"Converting: {os.path.join(subdir, fname)}", end="  ... ", flush=True)
            try:
                md = pdf_to_markdown(pdf_path)
                with open(md_path, "w", encoding="utf-8") as f:
                    f.write(f"# {stem}\n\n")
                    f.write(md)
                pages = len(pypdf.PdfReader(pdf_path).pages)
                print(f"done ({pages} pages → {os.path.basename(md_path)})")
                converted.append(md_path)
            except Exception as e:
                print(f"FAILED: {e}")

    print(f"\nConverted {len(converted)} file(s).")


if __name__ == "__main__":
    main()
