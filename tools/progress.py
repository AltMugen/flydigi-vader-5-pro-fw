"""Compare a work-in-progress image with a verified factory release."""

import sys
from pathlib import Path


def main(image, reference):
    built = Path(image).read_bytes()
    stock = Path(reference).read_bytes()
    same = sum(a == b for a, b in zip(built, stock))
    extra = max(0, len(built) - len(stock))
    print(
        f"{same}/{len(stock)} equal positions ({100 * same / len(stock):.2f}%), "
        f"{len(stock) - same} different or missing, {extra} extra"
    )


if __name__ == "__main__":
    main(*sys.argv[1:])
