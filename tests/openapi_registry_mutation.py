"""A second build and one controller edit drive both consumers without a manifest edit."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

source, cmake, compiler = sys.argv[1:]
source = Path(source)
with tempfile.TemporaryDirectory(prefix="flashcards-openapi-mutation-") as work:
    clone = Path(work) / "source"
    build = Path(work) / "build"
    shutil.copytree(source, clone, ignore=shutil.ignore_patterns(".git", "build", "__pycache__", ".cache"))
    subprocess.run([cmake, "-S", str(clone), "-B", str(build), "-G", "Ninja",
                    f"-DCMAKE_CXX_COMPILER={compiler}", "-DCMAKE_BUILD_TYPE=Release",
                    "-DFLASHCARDS_BUILD_HTTP=OFF", "-DFLASHCARDS_BUILD_TESTS=ON"], check=True)

    def verify(expected, output_name):
        subprocess.run([cmake, "--build", str(build), "--parallel", "3",
                        "--target", "flashcards-openapi", "flashcards-http-shadow"], check=True)
        output = Path(work) / output_name
        subprocess.run([str(build / "flashcards-openapi"), str(clone / "docs/openapi-info.json"), str(output)], check=True)
        doc = json.loads(output.read_text())
        shadow = json.loads(subprocess.check_output([build / "flashcards-http-shadow"]))
        assert doc["paths"]["/health"]["get"]["summary"] == shadow["/health"]["get"]["summary"] == expected
        return output

    artifact = source / "docs/site/openapi.yaml"
    expected = json.loads(artifact.read_text())["paths"]["/health"]["get"]["summary"]
    beginning = verify(expected, "original.yaml")
    assert beginning.read_bytes() == artifact.read_bytes()

    controller = clone / "src/controllers/health.cppm"
    before = controller.read_text()
    altered = "Изменение только в аннотации контроллера"
    assert before.count(expected) == 1
    controller.write_text(before.replace(expected, altered, 1))
    after = verify(altered, "altered.yaml")
    document = json.loads(after.read_text())
    document["paths"]["/health"]["get"]["summary"] = expected
    assert document == json.loads(artifact.read_text())
