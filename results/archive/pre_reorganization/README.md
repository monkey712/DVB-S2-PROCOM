# Historical simulator output

This directory preserves the `layered_f32_oms` simulator result found before
the LDPC workspace reorganization. The output contains 16,384 samples. The
current PLIO input and four-batch configuration contain 32,768 samples, so this
archive is not a pass result for the current configuration.

`frame_lane_mapping.csv` is historical F16/F32 lane-mapping metadata and is
not used by the current top-level graph.

The full pre-reorganization workspace, including the old audit report and
generated tool state, was backed up outside this directory before files moved.
