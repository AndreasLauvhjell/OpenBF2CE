"""Resolve explicit read-only inputs without machine-specific fallbacks.

BF2_LINUX_SERVER_DIR holds bin/ia-32/bf2. BF2_RETAIL_GAME_DIR holds the original
Windows 1.50 images. Explicit paths take precedence; missing configuration fails
only when a caller needs that input. Importing analysis helpers needs neither.
"""
import os
from pathlib import Path


def input_path(value, variable, *suffix):
    """Return an explicit path or an environment directory plus its suffix."""
    if value is not None:
        return Path(value).expanduser()
    directory = os.environ.get(variable)
    if not directory:
        raise ValueError(f"set {variable} to the input directory")
    return Path(directory).expanduser().joinpath(*suffix)


def require_input(parser, args, option, variable, *suffix):
    """Resolve an argparse path, reporting its option on missing configuration."""
    attr = option.removeprefix("--").replace("-", "_")
    try:
        setattr(args, attr, input_path(getattr(args, attr), variable, *suffix))
    except ValueError as error:
        parser.error(f"{error}, or supply {option}")
