# Destructor classifier omissions

The broad flag-bit-0 / return-this / RET4 / deallocation suffix selects an inspection population only. Both original x86 PEs must have that suffix and at least one must fail the destruction-only rule. This sample measures omissions; it grants no source ties.

Population: 115 rejected pairs. Seed: 60491. Sample: 40 pairs.

Destruction-only bodies missed: 8. Written cleanup: 29. Undecided: 3.

The [per-pair judgments](../../../tools/tracks/fixtures/destructor-rejected.csv) record both body hashes. The [callee inventory](../../../tools/tracks/fixtures/destructor-callees.csv) records the inspected instructions for each of the 48 client callees and its dedicated counterpart. Written cleanup, source-only typed teardown and unproved transitive/member ownership are excluded from automatic destruction-only evidence. Source destructor ties remain independent.

Zero stores qualify only as the complete reset triple of a recognized vector tidy. Even that instruction pattern cannot distinguish an authored imitation from compiler output; an implicit source destructor still requires independent class/member evidence.
