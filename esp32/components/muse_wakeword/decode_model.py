"""Decode the checked-in Base64 transport form of the upstream model."""
import base64
import pathlib
import sys

source, target = map(pathlib.Path, sys.argv[1:])
target.write_bytes(base64.b64decode(source.read_text()))
