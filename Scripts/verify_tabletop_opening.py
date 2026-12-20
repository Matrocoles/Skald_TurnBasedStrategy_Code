"""Read one Development server log and validate the authoritative opening trace."""
import argparse
from pathlib import Path


def require(ok, message):
    if not ok:
        raise ValueError(message)


def verify(lines, reverse=None):
    players = []
    reserves = {}
    finished = set()
    stage = "deal"
    active = None
    batches = 0
    for line_number, line in enumerate(lines, 1):
        if "SKALD_OPEN " not in line:
            continue
        event, *values = line.split("SKALD_OPEN ", 1)[1].split()
        args = list(map(int, values))
        require(event == stage, f"line {line_number} expected {stage}, got {event}")
        if event == "deal":
            count, *players = args
            require(count == 42 and len(players) == len(set(players)) == 2, "invalid deal")
            reserves = dict.fromkeys(players, 69)
            stage = "choice"
        elif event == "choice":
            campaign, winner, active, a, b = args
            require(campaign == int(len(finished) == 2), "wrong contest")
            require(1 <= a <= 6 and 1 <= b <= 6 and a != b, "unresolved roll")
            require(winner == players[int(b > a)] and active in players, "invalid choice")
            if reverse is not None:
                require((winner == active) == (bool(campaign) == reverse), "wrong choice policy")
            stage = "start" if campaign else "batch"
        elif event == "batch":
            who, site, amount, remaining = args
            require(who == active and site > 0, "invalid seat or site")
            require(1 <= amount <= min(5, reserves[who]), "illegal batch")
            require(remaining == reserves[who] - amount, "incorrect reserve")
            reserves[who] = remaining
            batches += 1
            other = players[1 - players.index(who)]
            if reserves[other]:
                active = other
            elif not remaining:
                stage = "totals"
        elif event == "totals":
            who, *totals = args
            require(who in players and who not in finished, "invalid totals seat")
            require(totals == [21, 3, 120, 30], "incorrect allocation")
            finished.add(who)
            if len(finished) == 2:
                stage = "choice"
        elif event == "start":
            require(args == [active], "incorrect first player")
            stage = "done"
    require(stage == "done", f"incomplete opening, expected {stage}")
    return batches, active


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    with args.log.open(encoding="utf-8-sig", errors="replace") as source:
        count, first = verify(source)
    print(f"Opening passed with {count} batches and starting player {first}")
