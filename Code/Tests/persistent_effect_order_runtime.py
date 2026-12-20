#!/usr/bin/env python3
"""Check production list insertion/visitation without engine startup or sound."""
import argparse
from pathlib import Path
from console_bindings_runtime import run_fixture


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine-build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    return run_fixture(args.engine_build, args.output, Path(__file__).with_suffix(".cpp"),
                       included_sources=("Game/Objects/Fx/PersistentExplosionEffectManager.cpp",
                                         "IO/Network/NetworkLayer/Socket/UDPSocket.cpp"))


if __name__ == "__main__":
    raise SystemExit(main())
