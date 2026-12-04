"""Regression for repository-relative and package-local Doxygen links."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from documentation_links import materialize_sources, verify_assets


class DocumentationLinks(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        home = Path(temporary.name)
        self.source = home / "repo"
        self.html = home / "html"
        self.html.mkdir()
        (self.html / "index.html").write_text("<title>Home</title>")
        (self.source / "src").mkdir(parents=True)
        (self.source / "src" / "demo.cpp").write_text("1 < 2")
        (self.source / "libs" / "sender" / "tests").mkdir(parents=True)
        (self.source / "libs" / "sender" / "tests" / "demo.cpp").write_text("3 < 4")

    def test_links_are_relative_to_the_appropriate_source(self):
        (self.html / "home.html").write_text('<a href="../src/demo.cpp">Source</a>')
        (self.html / "directory.html").write_text(
            '<title>Flashcards: libs/sender Directory Reference</title>'
            '<a href="tests/demo.cpp">Package test</a>'
        )
        self.assertEqual(
            materialize_sources(self.html, self.source),
            {"code/src/demo.cpp.html", "code/libs/sender/tests/demo.cpp.html"},
        )
        self.assertEqual(verify_assets(self.html), (5, 2))
        self.assertIn("3 &lt; 4", (self.html / "code/libs/sender/tests/demo.cpp.html").read_text())

    def test_missing_and_traversal_links_are_rejected(self):
        page = self.html / "directory.html"
        for link in ("tests/missing.cpp", "tests/../../src/demo.cpp"):
            with self.subTest(link=link):
                page.write_text(
                    '<title>Flashcards: libs/sender Directory Reference</title>'
                    f'<a href="{link}">Invalid input</a>'
                )
                with self.assertRaises(ValueError):
                    materialize_sources(self.html, self.source)


if __name__ == "__main__":
    unittest.main()
