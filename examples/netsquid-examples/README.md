# NetSquid scripts

These scripts run the NetSquid side of the comparison in the paper: chained
entanglement swapping (`chained-entanglement-swapping/ent_swap.py`) and nested
distillation (`nested-distillation/distill_nested.py`). They are not part of
the ns-3 build.

To run them you need [NetSquid](https://netsquid.org), which has its own
licence, and two files that are not in this repository:

| Script | Needs, in the same directory |
| --- | --- |
| `ent_swap.py` | `repeater_chain.py` |
| `distill_nested.py` | `entanglenodes.py` |

Both are example files of the NetSquid package (`netsquid/examples/`). The
paper used versions in which the repeater chain protocol and the entangle
nodes protocol were replaced. Because they are part of NetSquid and under the
NetSquid Software End User License Conditions, they are not distributed here;
take them from your own NetSquid installation.
