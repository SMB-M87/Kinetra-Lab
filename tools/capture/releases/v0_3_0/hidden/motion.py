from __future__ import annotations


def eased(share: float) -> float:
    share = min(1.0, max(0.0, share))
    return share * share * share * (share * (share * 6 - 15) + 10)
