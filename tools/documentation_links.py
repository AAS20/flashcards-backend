"""Make repository-relative example links usable in an offline Doxygen HTML bundle."""
from html import escape, unescape
from html.parser import HTMLParser
from pathlib import Path, PurePosixPath
import re
from urllib.parse import unquote, urlsplit

SOURCE_AREAS = {"src", "libs", "tools", "examples", "tests"}
SOURCE_LINK = re.compile(r'(\bhref=")((?:\.\./)?(?:src|libs|tools|examples|tests)/[^"#?]+)(")')
DIRECTORY_TITLE = re.compile(r"<title>[^<]+: ([^<]+) Directory Reference</title>")



def materialize_sources(html_dir, root):
    root, html_dir = root.resolve(), html_dir.resolve()
    generated = set()
    for page in sorted(html_dir.glob("*.html")):
        content = page.read_text()
        package = None
        if directory := DIRECTORY_TITLE.search(content):
            candidate = PurePosixPath(unescape(directory[1]))
            if len(candidate.parts) == 2 and candidate.parts[0] == "libs" and ".." not in candidate.parts:
                package = candidate
        def replace(match):
            href = unescape(match[2])
            if href.startswith("../"):
                rel = PurePosixPath(href[3:])
            elif package is not None:
                rel = package / href
            else:
                return match[0]
            if (rel.is_absolute() or ".." in rel.parts or rel.parts[0] not in SOURCE_AREAS or
                    (rel.suffix not in {".cpp", ".cppm", ".h", ".hpp", ".py"} and rel.name != "CMakeLists.txt")):
                raise ValueError(f"unrecognised source reference in {page.name}")
            src = root.joinpath(*rel.parts)
            if not src.is_file() or src.resolve() != src or src.stat().st_size > 1024*1024:
                raise ValueError(f"missing or unsupported source reference: {rel}")
            leaf = "code/" + rel.as_posix() + ".html"
            dst = html_dir / leaf
            if dst.resolve() != dst:
                raise ValueError(f"unsafe documentation output for {rel}")
            if leaf not in generated:
                dst.parent.mkdir(parents=True, exist_ok=True)
                name = escape(rel.as_posix())
                dst.write_text('<!doctype html><meta charset="utf-8"><title>'+name+'</title>'
                               '<h1>'+name+'</h1><pre><code>'+escape(src.read_text())+'</code></pre>\n')
                generated.add(leaf)
            return match[1] + escape(leaf, quote=True) + match[3]
        revised = SOURCE_LINK.sub(replace, content)
        if revised != content:
            page.write_text(revised)
    return generated


class References(HTMLParser):
    def __init__(self):
        super().__init__()
        self.values = []

    def handle_starttag(self, tag, attrs):
        self.values.extend(value for key,value in attrs if key in {"href","src"} and value)


def verify_assets(directory):
    root = Path(directory).resolve()
    seen = 0
    pages = sorted(root.rglob("*.html"))
    if not (root/"index.html").is_file() or not pages:
        raise ValueError("Doxygen has not produced an HTML index")
    for page in pages:
        parser = References()
        parser.feed(page.read_text())
        for value in parser.values:
            url = urlsplit(value)
            if url.scheme or url.netloc or not url.path:
                continue
            target = (page.parent / unquote(url.path)).resolve()
            if not target.is_relative_to(root) or not target.exists():
                raise ValueError(f"broken local reference: {page.relative_to(root)} -> {value}")
            seen += 1
    return len(pages), seen


def finalize(directory, source):
    links = materialize_sources(directory, source)
    page_count, local_links = verify_assets(directory)
    print(f"Doxygen HTML: {page_count} pages; {len(links)} linked source files; "
          f"{local_links} local file references checked.")
