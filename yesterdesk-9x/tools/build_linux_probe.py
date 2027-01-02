#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the headless Linux runner for guest tests and benchmarks."""
import argparse
from native_app import build_probe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--opengl', action='store_true')
    args = parser.parse_args()
    print(build_probe(opengl=args.opengl))


if __name__ == '__main__':
    main()
