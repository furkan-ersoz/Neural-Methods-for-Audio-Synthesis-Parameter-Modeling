import subprocess
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from render import BUILD  # noqa: E402


@pytest.fixture(scope="session")
def make_set(tmp_path_factory):
    """Küçük bir DataGen seti üretir; aynı istek aynı klasörü döndürür."""
    made = {}

    def make(clips, seed=1, channels="mono", character="datagen", wav=0):
        key = (clips, seed, channels, character, wav)
        if key not in made:
            made[key] = tmp_path_factory.mktemp("set") / "data"
            subprocess.run([BUILD / "synths/SynthV4/SynthV4DataGen", "--out", made[key], "--clips", str(clips), "--seed", str(seed),
                            "--channels", channels, "--character", character, "--wav", str(wav)], check=True, capture_output=True)
        return made[key]
    return make
