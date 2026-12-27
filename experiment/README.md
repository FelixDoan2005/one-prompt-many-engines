# Experiment evidence

Working records of the ten-hour run, collected afterwards from its scratch folder `work/`. The engine does not need anything here.

| Path | Content |
|---|---|
| `work/` | Scripts, job files, logs, tuning records, development games and openings, under their original names |
| `work/matches.log`, `work/m/` | Results of the development matches |
| `work/nets.log`, `work/nets/` | Settings (`.json`), training logs and checks of every network |
| `work/spsa*.log`, `work/spsa*.txt` | Tuning rounds |
| `work/gen*.log` | Self-play data generation, with seeds |
| `work/final_log/` | Checks of the released file on the day |
| `interim/entry_2153Z/` | Source and network of the opponent in the final matches. Builds to SHA-256 `1cb85137...` |
| `interim/entry_2314Z_before_clock_fix/` | Source and network of the build that played `matches/before_clock_fix/`. Builds to `c975a584...` |
| `checkpoint/` | Training checkpoint of the final network (`avg7.pt`) and 4,096 sample positions with the trainer's outputs, for `test_net` |
| `manifests/` | SHA-256 of the deleted raw data and executables, and of the files the author keeps offline |
| `original_docs/` | `README.md` and `.gitignore` as they stood at the end of the run |
| `requirements-training.txt` | Python packages used for training |

**Redaction.** In the files listed in `redacted_files.txt`, the local project path is replaced by `<REPO>`, the home folder by
`<HOME>`, and the account name in directory listings by `<USER> <GROUP>`. Nothing else in them was changed. Scripts that contain `<REPO>` need a real path before they run. The unredacted
originals are kept offline; `manifests/local_archive.sha256` lists their hashes.

**Left out.** Three processor-profile dumps, the source copies of single search variants (the edits themselves are in
`work/abl*.py`) and the checkpoints of the other networks are kept offline only.
