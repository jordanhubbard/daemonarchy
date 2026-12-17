"""Repository tests: each runs from the runfiles root with only the files it reads at their repository paths."""

load(":inputs.bzl", "TEST_INPUTS")

_INTERPRETERS = {"py": "python3", "sh": "bash", "lua": "lua5.4"}

def repo_test(name, size = "small", tags = [], env = {}, extra_data = []):
    """Runs tests/<file> where <name> is the file name with "-" and "." written as "_"."""
    ext = name.rsplit("_", 1)[1]
    src = name[:-len(ext) - 1].replace("_", "-") + "." + ext
    native.sh_test(
        name = name,
        srcs = ["run-test.sh"],
        args = [_INTERPRETERS[ext], "tests/" + src],
        data = [":" + src] + TEST_INPUTS[name] + extra_data,
        size = size,
        tags = tags,
        env = dict({"HOME": "/tmp"}, **env),
    )
