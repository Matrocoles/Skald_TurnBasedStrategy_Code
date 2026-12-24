"""Budget enforcement shared by the background Blender worker and portable tests."""


def reduce_to_budget(target, measure, collapse):
    if target <= 0:
        raise ValueError("Invalid triangle target")
    counts = [measure()]
    for step in range(9):
        count = counts[-1]
        if count <= 0:
            raise ValueError("Empty model")
        if count <= target:
            return counts
        if step == 8:
            break
        # Preserve detail on the first pass. Increase headroom only on slow progress.
        fraction = 0.98
        if step and count >= 0.99 * counts[-2]:
            fraction = max(0.75, 0.98 - 0.04 * step)
        collapse(fraction * target / count)
        counts.append(measure())
    raise ValueError(f"Triangle limit {target} missed after reductions {counts}")
