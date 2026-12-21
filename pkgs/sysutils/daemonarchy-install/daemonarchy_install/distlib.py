"""Loads ``dist.py`` (DIST-001), the one implementation of the distribution format.

Search order: ``$DAEMONARCHY_DIST``; ``build/dist/dist.py`` of the repository this package sits in; the installer medium's
copy ``/usr/local/libexec/daemonarchy-installer/dist.py``. The format code is not duplicated here."""
import importlib.util
import os

_MEDIUM = "/usr/local/libexec/daemonarchy-installer/dist.py"
_cached = None


def candidates():
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.abspath(os.path.join(here, "..", "..", "..", ".."))
    return [p for p in (os.environ.get("DAEMONARCHY_DIST"), os.path.join(repo, "build", "dist", "dist.py"), _MEDIUM) if p]


def load():
    global _cached
    if _cached is None:
        for path in candidates():
            if os.path.isfile(path):
                spec = importlib.util.spec_from_file_location("daemonarchy_dist", path)
                module = importlib.util.module_from_spec(spec)
                spec.loader.exec_module(module)
                _cached = module
                break
        else:
            raise ImportError("dist.py not found; looked in: %s" % ", ".join(candidates()))
    return _cached
